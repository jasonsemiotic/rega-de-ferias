"""Serviço companheiro da rega automática.

Roda num PC ou Raspberry Pi ligado na mesma rede Wi-Fi da placa:
  python -m rega.principal            # serviço contínuo
  python -m rega.principal relatorio  # baixa os dados da placa e mostra o padrão aprendido
  python -m rega.principal regioes    # tira uma foto e desenha as regiões de cada vaso
  python -m rega.principal saude      # tira a foto diária agora e avalia

O que ele faz:
  - a cada hora busca a previsão do tempo da sua região (Open-Meteo) e envia a ET0 para a placa
  - a cada hora (historico_min) grava umidade + clima em dados/historico.csv
  - quando uma bomba liga: grava um vídeo da rega e manda uma foto no Telegram
  - 3 fotos por dia (fotos_horas): salvas com data, hora e umidades no nome, registradas em
    fotos/registro.csv e enviadas para uma pasta do Google Drive (rclone); a das 13 h avalia a saúde
A rega NÃO depende deste serviço: se o computador desligar, a placa continua regando.
"""
import csv
import datetime as dt
import logging
import os
import sys
import time

import yaml

from . import aprendizado, camera, clima, drive, saude
from .esp import Placa
from .telegram_envio import Telegram

log = logging.getLogger("rega")


def carregar_config(caminho="config.yaml"):
    with open(caminho, encoding="utf-8") as f:
        return yaml.safe_load(f)


class Servico:
    def __init__(self, cfg):
        self.cfg = cfg
        self.placa = Placa(cfg["esp"]["url"])
        tg = cfg.get("telegram", {})
        self.tg = Telegram(tg.get("token", ""), tg.get("chat_id", ""))
        self.dados = cfg.get("dados", "./dados")
        for sub in ("", "fotos", "videos", "saude"):
            os.makedirs(os.path.join(self.dados, sub), exist_ok=True)
        self.ultimo_status = None
        self.ultima_bomba = -1
        self.ultimo_clima = 0.0
        self.clima_atual = None
        self.ultimo_hist = 0.0
        self.dia_foto = None
        self.fotos_feitas = set()   # (data, hora) das fotos programadas já tiradas
        self.gravando = None

    # ------------------------------------------------------------ clima
    def atualizar_clima(self, forcar=False):
        c = self.cfg.get("clima", {})
        if not c.get("ativo", True):
            return
        if not forcar and time.time() - self.ultimo_clima < c.get("intervalo_min", 60) * 60:
            return
        self.ultimo_clima = time.time()
        loc = self.cfg["local"]
        try:
            prev = clima.previsao_hoje(loc["latitude"], loc["longitude"], loc.get("fuso", "America/Sao_Paulo"))
            self.clima_atual = prev
            resp = self.placa.enviar_clima(prev["et0"], prev["tmax"], prev["chuva"])
            log.info("Clima: ET0 %.1f mm, máx %.0f°C -> fator %.2f", prev["et0"], prev["tmax"], resp.get("factor", 1))
        except Exception as e:  # rede instável não pode derrubar o serviço
            log.warning("Clima: %s", e)

    # ------------------------------------------------------------ histórico
    def gravar_historico(self, st):
        if time.time() - self.ultimo_hist < self.cfg.get("historico_min", 60) * 60:
            return
        self.ultimo_hist = time.time()
        arq = os.path.join(self.dados, "historico.csv")
        novo = not os.path.exists(arq)
        c = self.clima_atual or {}
        with open(arq, "a", newline="", encoding="utf-8") as f:
            w = csv.writer(f, delimiter=";")
            if novo:
                w.writerow(["data_hora", "fase", "fator_clima"] +
                           [f"{k}_{i + 1}" for i in range(len(st["pots"])) for k in ("umidade", "ml_hoje", "estado")] +
                           clima.COLUNAS)
            linha = [dt.datetime.now().strftime("%Y-%m-%d %H:%M"), st.get("ferias", {}).get("phase", ""),
                     st.get("climateFactor", 1)]
            for p in st["pots"]:
                linha += [p["percent"] if p["sensorOk"] else "", p["mlToday"], p["state"]]
            linha += clima.valores_csv(c)
            w.writerow(linha)

    # ------------------------------------------------------------ câmera
    def cam_ok(self):
        c = self.cfg.get("camera", {})
        return c.get("ativo") and c.get("rtsp") and camera.ffmpeg_ok()

    def rega_comecou(self, st, i):
        p = st["pots"][i]
        nome = p["name"]
        log.info("Rega começou: %s", nome)
        if not self.cam_ok():
            return
        agora = dt.datetime.now()
        pasta = os.path.join(self.dados, "videos", agora.strftime("%Y-%m-%d"))
        os.makedirs(pasta, exist_ok=True)
        base = f"{agora:%H%M%S}_vaso{i + 1}"
        cam = self.cfg["camera"]
        if self.cfg["telegram"].get("foto_a_cada_rega", True):
            jpg = os.path.join(pasta, base + ".jpg")
            if camera.foto(cam["rtsp"], jpg, timeout=15):
                self.tg.foto(jpg, f"💧 {nome}: rega começou ({p['percent']:.0f}% de umidade)")
        segundos = max(int(p.get("remaining", 60)), 10) + int(cam.get("segundos_extra", 20))
        mp4 = os.path.join(pasta, base + ".mp4")
        self.gravando = (camera.iniciar_video(cam["rtsp"], mp4, segundos), mp4, nome)

    def conferir_video(self):
        if not self.gravando:
            return
        proc, mp4, nome = self.gravando
        if proc.poll() is None:
            return
        self.gravando = None
        log.info("Vídeo salvo: %s", mp4)
        if self.cfg["telegram"].get("video_a_cada_rega") and os.path.exists(mp4):
            if os.path.getsize(mp4) < 45 * 1024 * 1024:
                self.tg.video(mp4, f"🎥 Rega de {nome}")

    # ------------------------------------------------------------ fotos programadas + Drive
    def nome_foto(self, agora):
        """Nome com tudo o que ajuda a análise: data, hora, umidade de cada vaso, fase e clima.

        ex: 2026-12-01_0900_Floreira-1-42pc_Floreira-2-45pc_Vaso-lyrata-38pc_aprendendo_24C_ar68pc_et0-3.5.jpg
        (umidade da terra de cada vaso, fase, temperatura e umidade do ar agora, ET0 do dia)
        """
        st = self.ultimo_status or {}
        partes = [agora.strftime("%Y-%m-%d_%H%M")]
        for p in st.get("pots", []):
            nome = "".join(c if c.isalnum() else "-" for c in p["name"]).strip("-")
            partes.append(f"{nome}-{p['percent']:.0f}pc" if p.get("sensorOk") else f"{nome}-sensor")
        if st.get("ferias", {}).get("phase"):
            partes.append(st["ferias"]["phase"])
        c = self.clima_atual or {}
        if c.get("temp") is not None:
            partes.append(f"{c['temp']:.0f}C")
        if c.get("umid") is not None:
            partes.append(f"ar{c['umid']:.0f}pc")
        if c.get("et0") is not None:
            partes.append(f"et0-{c['et0']:.1f}")
        return "_".join(partes) + ".jpg"

    def registrar_foto(self, agora, jpg, medidas):
        """Linha em fotos/registro.csv (também vai para o Drive): facilita a análise por outra IA."""
        arq = os.path.join(self.dados, "fotos", "registro.csv")
        st = self.ultimo_status or {}
        c = self.clima_atual or {}
        novo = not os.path.exists(arq)
        with open(arq, "a", newline="", encoding="utf-8") as f:
            w = csv.writer(f, delimiter=";")
            if novo:
                w.writerow(["data", "hora", "arquivo", "fase", "dia_fase", "vaso", "umidade_terra_%", "ml_hoje",
                            "estado", "proxima_rega_h", "area_verde_%", "area_amarela_%"] + clima.COLUNAS)
            fer = st.get("ferias", {})
            prox = fer.get("nextRegaH", [])
            for i, p in enumerate(st.get("pots", [])):
                m = medidas.get(p["name"], {}) if medidas else {}
                w.writerow([agora.strftime("%Y-%m-%d"), agora.strftime("%H:%M"), os.path.basename(jpg),
                            fer.get("phase", ""), fer.get("day", ""), p["name"],
                            f"{p['percent']:.0f}" if p.get("sensorOk") else "", p.get("mlToday", ""),
                            p.get("state", ""), prox[i] if i < len(prox) else "",
                            f"{100 * m['verde']:.1f}" if m else "", f"{100 * m['amarelo']:.1f}" if m else ""]
                           + clima.valores_csv(c))
        return arq

    def fotos_programadas(self, forcar_hora=None):
        cam = self.cfg.get("camera", {})
        agora = dt.datetime.now()
        horas = [int(h) for h in cam.get("fotos_horas", [9, 13, 17])]
        hora = forcar_hora if forcar_hora is not None else agora.hour
        chave = (agora.strftime("%Y-%m-%d"), hora)
        if forcar_hora is None and (hora not in horas or chave in self.fotos_feitas):
            return
        self.fotos_feitas.add(chave)
        if not self.cam_ok():
            return
        self.atualizar_clima(forcar=True)  # condições do momento da foto
        pasta = os.path.join(self.dados, "fotos", agora.strftime("%Y-%m"))
        os.makedirs(pasta, exist_ok=True)
        jpg = os.path.join(pasta, self.nome_foto(agora))
        if not camera.foto(cam["rtsp"], jpg):
            log.warning("Foto das %02d h falhou", hora)
            return
        medidas = {}
        try:
            medidas = saude.medir_foto(jpg, self.cfg.get("regioes", []))
        except Exception as e:
            log.warning("Medição da foto falhou: %s", e)
        registro = self.registrar_foto(agora, jpg, medidas)
        d = self.cfg.get("drive", {})
        if d.get("ativo") and d.get("destino"):
            destino = d["destino"].rstrip("/")
            ok = drive.enviar(jpg, f"{destino}/{agora:%Y-%m}") and drive.enviar(registro, destino)
            if not ok:  # sem internet agora: tenta mandar tudo que faltou na próxima foto
                self.drive_pendente = True
            elif getattr(self, "drive_pendente", False):
                self.drive_pendente = not drive.sincronizar(os.path.join(self.dados, "fotos"), destino)
            log.info("Foto %s %s", os.path.basename(jpg), "enviada ao Drive" if ok else "salva (Drive pendente)")
        if hora == int(cam.get("foto_saude_hora", 13)):
            self.avaliar_saude(jpg, medidas, agora)

    # ------------------------------------------------------------ saúde
    def foto_diaria(self, forcar=False):
        """Compatibilidade: tira a foto de saúde agora."""
        self.fotos_programadas(forcar_hora=int(self.cfg.get("camera", {}).get("foto_saude_hora", 13)))

    def avaliar_saude(self, jpg, medidas, agora):
        hoje = agora.strftime("%Y-%m-%d")
        regioes = self.cfg["regioes"]
        if not medidas:
            return
        fase = (self.ultimo_status or {}).get("ferias", {}).get("phase", "")
        arq = os.path.join(self.dados, "saude.csv")
        saude.registrar(arq, hoje, fase, medidas, jpg)
        s = self.cfg.get("saude", {})
        alertas = saude.avaliar(saude.ler(arq), s.get("queda_verde_alerta", 0.2),
                                s.get("aumento_amarelo_alerta", 0.05), s.get("dias_confirmacao", 2))
        legenda = "📷 Foto do dia (saúde)\n" + "\n".join(
            f"{v}: verde {100 * m['verde']:.0f}% · amarelo {100 * m['amarelo']:.0f}%" for v, m in medidas.items())
        if alertas:
            legenda += "\n\n⚠️ Atenção:\n" + "\n".join(f"{v}: {msg}" for v, msg in alertas)
        self.tg.foto(jpg, legenda)
        if self.cfg.get("visao", {}).get("claude_ativo"):
            try:
                from . import visao_claude
                res = visao_claude.avaliar_foto(jpg, [r["nome"] for r in regioes],
                                                self.cfg["visao"].get("modelo", "claude-opus-5-5"))
                if res:
                    self.tg.mensagem(visao_claude.texto_telegram(res))
            except Exception as e:
                log.warning("Avaliação pelo Claude falhou: %s", e)

    # ------------------------------------------------------------ laço
    def passo(self):
        try:
            st = self.placa.status()
        except Exception as e:
            log.warning("Placa não respondeu: %s", e)
            return
        self.ultimo_status = st
        bomba = st.get("activePump", -1)
        if bomba >= 0 and self.ultima_bomba != bomba:
            self.rega_comecou(st, bomba)
        self.ultima_bomba = bomba
        self.conferir_video()
        self.atualizar_clima()
        self.gravar_historico(st)
        self.fotos_programadas()

    def rodar(self):
        log.info("Serviço iniciado. Placa: %s · câmera: %s", self.placa.url, "ok" if self.cam_ok() else "desligada")
        while True:
            self.passo()
            time.sleep(self.cfg["esp"].get("intervalo_s", 5))


def relatorio(cfg):
    placa = Placa(cfg["esp"]["url"])
    st = placa.status()
    texto = placa.baixar("/aprendizado.csv")
    dados = cfg.get("dados", "./dados")
    os.makedirs(dados, exist_ok=True)
    with open(os.path.join(dados, "aprendizado.csv"), "w", encoding="utf-8") as f:
        f.write(texto)
    with open(os.path.join(dados, "leituras.csv"), "w", encoding="utf-8") as f:
        f.write(placa.baixar("/leituras.csv"))
    fer = st.get("ferias", {})
    inicio = fer.get("learnStart") or 0
    plano = aprendizado.calcular_plano(aprendizado.ler_amostras(texto), inicio, fer.get("learnDays", 7),
                                       len(st["pots"]))
    print(f"Fase: {fer.get('phase')} (dia {fer.get('day')})")
    print(aprendizado.texto_plano(plano, [p["name"] for p in st["pots"]]))
    print(f"Arquivos salvos em {dados}/aprendizado.csv e leituras.csv")


def main():
    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(message)s")
    cfg = carregar_config(os.environ.get("REGA_CONFIG", "config.yaml"))
    cmd = sys.argv[1] if len(sys.argv) > 1 else "rodar"
    if cmd == "relatorio":
        relatorio(cfg)
    elif cmd == "regioes":
        jpg = os.path.join(cfg.get("dados", "./dados"), "regioes.jpg")
        os.makedirs(os.path.dirname(jpg), exist_ok=True)
        if not camera.foto(cfg["camera"]["rtsp"], jpg):
            sys.exit("Não consegui tirar a foto: confira o endereço rtsp no config.yaml")
        saude.desenhar_regioes(jpg, cfg["regioes"], jpg)
        print("Abra", jpg, "e ajuste as caixas em config.yaml se precisar.")
    elif cmd == "saude":
        s = Servico(cfg)
        s.ultimo_status = s.placa.status()
        s.foto_diaria(forcar=True)
    else:
        Servico(cfg).rodar()


if __name__ == "__main__":
    main()
