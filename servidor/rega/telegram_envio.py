"""Envio de mensagens/fotos/vídeos para o Telegram.

Só ENVIA. Quem lê os comandos (getUpdates) é a placa: dois programas lendo
o mesmo bot roubariam as mensagens um do outro.
"""
import requests


class Telegram:
    def __init__(self, token, chat_id):
        self.token = token
        self.chat_id = str(chat_id)

    @property
    def ativo(self):
        return bool(self.token and self.chat_id)

    def _url(self, metodo):
        return f"https://api.telegram.org/bot{self.token}/{metodo}"

    def mensagem(self, texto):
        if not self.ativo:
            return False
        r = requests.post(self._url("sendMessage"), data={"chat_id": self.chat_id, "text": texto}, timeout=20)
        return r.ok

    def foto(self, caminho, legenda=""):
        if not self.ativo:
            return False
        with open(caminho, "rb") as f:
            r = requests.post(self._url("sendPhoto"), data={"chat_id": self.chat_id, "caption": legenda[:1000]},
                              files={"photo": f}, timeout=60)
        return r.ok

    def video(self, caminho, legenda=""):
        if not self.ativo:
            return False
        with open(caminho, "rb") as f:
            r = requests.post(self._url("sendVideo"), data={"chat_id": self.chat_id, "caption": legenda[:1000]},
                              files={"video": f}, timeout=180)
        return r.ok
