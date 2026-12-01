"""Cliente HTTP da placa (API do firmware RegaAutomatica)."""
import requests


class Placa:
    def __init__(self, url, timeout=8):
        self.url = url.rstrip("/")
        self.timeout = timeout

    def status(self):
        r = requests.get(self.url + "/api/status", timeout=self.timeout)
        r.raise_for_status()
        return r.json()

    def enviar_clima(self, et0, tmax, chuva):
        r = requests.post(self.url + "/api/clima",
                          data={"et0": f"{et0:.2f}", "tmax": f"{tmax:.1f}", "chuva": f"{chuva:.1f}"},
                          timeout=self.timeout)
        r.raise_for_status()
        return r.json()

    def baixar(self, caminho):
        r = requests.get(self.url + caminho, timeout=30)
        if r.status_code == 404:
            return ""
        r.raise_for_status()
        return r.content.decode("utf-8", errors="replace")
