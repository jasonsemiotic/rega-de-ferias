"""Saúde das plantas pela imagem da câmera (sem nuvem, roda no Raspberry).

Para cada região (vaso) da foto diária mede:
  - verde:   fração de pixels de folha verde (matiz 65°-170°, saturado, não escuro)
  - amarelo: fração de pixels amarelados (matiz 35°-65°): folha amarelando, secando ou queimando
  - exg:     índice de excesso de verde (2g - r - b) médio, sensível a folhas murchas/descoloridas

A semana de aprendizado vira a LINHA DE BASE. Depois, se o verde cair
(folhas caindo/murchas) ou o amarelo subir por alguns dias seguidos, avisa.
Câmeras mudam a cor com a luz do dia (o sol do fim de tarde deixa tudo
laranja). Por isso: (1) antes de medir, a foto passa por um balanço de branco
"mundo cinza" (a média de cada cor da imagem inteira é igualada); (2) a foto é
sempre no mesmo horário; (3) o alerta precisa se repetir (dias_confirmacao).
Desenhe as regiões só sobre as FOLHAS: vaso de barro e parede bege contam como amarelo.
"""
import csv
import os
from statistics import median

import numpy as np
from PIL import Image


def balanco_branco(img):
    """Balanço de branco "mundo cinza": iguala a média de R, G e B da imagem."""
    a = np.asarray(img.convert("RGB"), dtype=np.float32)
    medias = a.reshape(-1, 3).mean(axis=0) + 1e-6
    a = np.clip(a * (medias.mean() / medias), 0, 255).astype(np.uint8)
    return Image.fromarray(a)


def medir(img, caixa):
    """img: PIL.Image (já com balanço de branco); caixa: [x, y, w, h] em frações."""
    W, H = img.size
    x, y, w, h = caixa
    rec = img.crop((int(x * W), int(y * H), int((x + w) * W), int((y + h) * H))).convert("RGB")
    rgb = np.asarray(rec, dtype=np.float32) / 255.0
    hsv = np.asarray(rec.convert("HSV"), dtype=np.float32)
    hue = hsv[..., 0] * 360.0 / 255.0
    sat = hsv[..., 1] / 255.0
    val = hsv[..., 2] / 255.0
    vivo = (sat > 0.18) & (val > 0.15)
    verde = vivo & (hue >= 65) & (hue <= 170)
    amarelo = vivo & (hue >= 35) & (hue < 65)
    soma = rgb.sum(axis=2) + 1e-6
    r, g, b = (rgb[..., k] / soma for k in range(3))
    exg = 2 * g - r - b
    planta = verde | amarelo
    return {
        "verde": float(verde.mean()),
        "amarelo": float(amarelo.mean()),
        "exg": float(exg[planta].mean()) if planta.any() else 0.0,
        "brilho": float(val.mean()),
    }


def medir_foto(caminho, regioes):
    img = balanco_branco(Image.open(caminho))
    return {r["nome"]: medir(img, r["caixa"]) for r in regioes}


CAMPOS = ["data", "fase", "vaso", "verde", "amarelo", "exg", "brilho", "foto"]


def registrar(arquivo, data, fase, medidas, foto):
    novo = not os.path.exists(arquivo)
    with open(arquivo, "a", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=CAMPOS, delimiter=";")
        if novo:
            w.writeheader()
        for vaso, m in medidas.items():
            w.writerow({"data": data, "fase": fase, "vaso": vaso, "foto": foto,
                        **{k: f"{m[k]:.4f}" for k in ("verde", "amarelo", "exg", "brilho")}})


def ler(arquivo):
    if not os.path.exists(arquivo):
        return []
    with open(arquivo, encoding="utf-8") as f:
        return list(csv.DictReader(f, delimiter=";"))


def avaliar(linhas, queda_verde=0.20, aumento_amarelo=0.05, dias_confirmacao=2):
    """Compara os últimos dias com a linha de base (fase 'aprendendo').

    Retorna lista de (vaso, mensagem) para os vasos em alerta.
    """
    alertas = []
    for vaso in sorted({l["vaso"] for l in linhas}):
        hist = [l for l in linhas if l["vaso"] == vaso]
        base = [l for l in hist if l["fase"] == "aprendendo"]
        if len(base) < 3:
            continue
        bv = median(float(l["verde"]) for l in base)
        ba = median(float(l["amarelo"]) for l in base)
        depois = [l for l in hist if l["fase"] != "aprendendo"]
        ultimos = depois[-dias_confirmacao:]
        if len(ultimos) < dias_confirmacao or bv <= 0.01:
            continue
        motivos = []
        if all(float(l["verde"]) < bv * (1 - queda_verde) for l in ultimos):
            atual = float(ultimos[-1]["verde"])
            motivos.append(f"área verde caiu {100 * (1 - atual / bv):.0f}% (folhas murchas ou caindo?)")
        if all(float(l["amarelo"]) > ba + aumento_amarelo for l in ultimos):
            atual = float(ultimos[-1]["amarelo"])
            motivos.append(f"amarelo/marrom subiu de {100 * ba:.0f}% para {100 * atual:.0f}% da imagem")
        if motivos:
            alertas.append((vaso, "; ".join(motivos)))
    return alertas


def desenhar_regioes(caminho, regioes, destino):
    from PIL import ImageDraw
    img = Image.open(caminho).convert("RGB")
    d = ImageDraw.Draw(img)
    W, H = img.size
    for r in regioes:
        x, y, w, h = r["caixa"]
        d.rectangle([x * W, y * H, (x + w) * W, (y + h) * H], outline=(255, 0, 0), width=4)
        d.text((x * W + 8, y * H + 8), r["nome"], fill=(255, 0, 0))
    img.save(destino)
