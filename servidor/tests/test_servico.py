from rega import principal


class PlacaFalsa:
    url = "http://falsa"

    def __init__(self):
        self.status_atual = {
            "activePump": -1, "climateFactor": 1.0, "ferias": {"phase": "aprendendo"},
            "pots": [{"name": "Floreira 1", "percent": 40.0, "sensorOk": True, "mlToday": 0, "state": "IDLE",
                      "remaining": 0}],
        }
        self.clima = []

    def status(self):
        return self.status_atual

    def enviar_clima(self, et0, tmax, chuva):
        self.clima.append(et0)
        return {"factor": 1.0}


def test_passo_grava_historico_e_detecta_rega(tmp_path, monkeypatch):
    cfg = {"esp": {"url": "http://falsa"}, "telegram": {}, "camera": {"ativo": False},
           "clima": {"ativo": True}, "local": {"latitude": -23.5, "longitude": -46.6},
           "regioes": [], "dados": str(tmp_path)}
    s = principal.Servico(cfg)
    s.placa = PlacaFalsa()
    monkeypatch.setattr(principal.clima, "previsao_hoje",
                        lambda *a, **k: {"data": "2026-12-01", "et0": 4.2, "tmax": 31, "chuva": 0, "umidade_ar": 60, "temp": 27.0})
    regas = []
    monkeypatch.setattr(s, "rega_comecou", lambda st, i: regas.append(i))
    s.passo()
    assert s.placa.clima == [4.2]
    assert (tmp_path / "historico.csv").read_text().count("\n") == 2
    s.placa.status_atual["activePump"] = 0
    s.passo()
    s.passo()
    assert regas == [0]          # avisa uma vez por rega, não a cada consulta


def test_fotos_programadas_nome_registro_e_drive(tmp_path, monkeypatch):
    import datetime as dt
    import shutil
    from PIL import Image

    cfg = {"esp": {"url": "http://falsa"}, "telegram": {},
           "camera": {"ativo": True, "rtsp": "rtsp://x", "fotos_horas": [9, 13, 17], "foto_saude_hora": 13},
           "drive": {"ativo": True, "destino": "gdrive:Rega/fotos"},
           "regioes": [{"nome": "Floreira 1", "caixa": [0, 0, 1, 1]}], "dados": str(tmp_path)}
    s = principal.Servico(cfg)
    s.ultimo_status = PlacaFalsa().status_atual
    s.ultimo_status["ferias"]["nextRegaH"] = [30]
    s.clima_atual = {"et0": 3.51, "tmax": 26, "chuva": 0, "umidade_ar": 70, "temp": 24.2, "umid": 68}
    monkeypatch.setattr(s, "atualizar_clima", lambda forcar=False: None)

    class Agora(dt.datetime):
        @classmethod
        def now(cls, tz=None):
            return cls(2026, 12, 1, 9, 0)

    monkeypatch.setattr(principal.dt, "datetime", Agora)
    monkeypatch.setattr(principal.camera, "ffmpeg_ok", lambda: True)
    monkeypatch.setattr(principal.camera, "foto",
                        lambda rtsp, destino, timeout=30: Image.new("RGB", (40, 40), (40, 140, 50)).save(destino) or True)
    enviados = []
    monkeypatch.setattr(principal.drive, "enviar", lambda arq, dest, timeout=180: enviados.append((arq, dest)) or True)

    s.fotos_programadas()
    s.fotos_programadas()                     # mesma hora: não repete
    assert len(enviados) == 2
    jpg, dest = enviados[0]
    assert dest == "gdrive:Rega/fotos/2026-12"
    assert jpg.endswith("2026-12-01_0900_Floreira-1-40pc_aprendendo_24C_ar68pc_et0-3.5.jpg")
    registro = (tmp_path / "fotos" / "registro.csv").read_text(encoding="utf-8").splitlines()
    assert len(registro) == 2 and ";Floreira 1;40;" in registro[1] and ";30;" in registro[1]
    cab, lin = registro[0].split(";"), registro[1].split(";")
    assert lin[cab.index("temp_agora_c")] == "24.2" and lin[cab.index("umid_ar_agora_%")] == "68"
    assert lin[cab.index("et0_mm")] == "3.51"
    assert enviados[1][1] == "gdrive:Rega/fotos"
    assert not (tmp_path / "saude.csv").exists()   # análise de saúde só na foto das 13 h
