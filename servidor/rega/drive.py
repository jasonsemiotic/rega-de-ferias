"""Envio das fotos para o Google Drive usando o rclone.

Por que rclone: funciona com conta Google pessoal (Gmail), faz o login uma vez
só (dá para autorizar pelo navegador de outro computador, já que a Raspberry
normalmente fica sem tela), renova o acesso sozinho e guarda a credencial no
arquivo de configuração DELE (~/.config/rclone/rclone.conf), fora deste
repositório. Nenhuma senha ou token fica no código.
"""
import logging
import shutil
import subprocess

log = logging.getLogger("rega")


def rclone_ok():
    return shutil.which("rclone") is not None


def enviar(arquivo, destino, timeout=180):
    """Copia um arquivo para destino (ex: "gdrive:Rega de férias/fotos/2026-12").

    Retorna True se deu certo. Falha de rede só gera aviso: a foto fica salva
    na Raspberry e o próximo envio tenta de novo com sincronizar().
    """
    if not rclone_ok():
        log.warning("rclone não instalado: foto não enviada ao Drive")
        return False
    try:
        r = subprocess.run(["rclone", "copy", str(arquivo), destino], timeout=timeout,
                           capture_output=True, text=True)
    except subprocess.TimeoutExpired:
        log.warning("Drive: tempo esgotado enviando %s", arquivo)
        return False
    if r.returncode != 0:
        log.warning("Drive: %s", r.stderr.strip()[-300:])
    return r.returncode == 0


def sincronizar(pasta_local, destino, timeout=600):
    """Envia o que faltou (fotos tiradas sem internet). Não apaga nada no Drive."""
    if not rclone_ok():
        return False
    try:
        r = subprocess.run(["rclone", "copy", str(pasta_local), destino], timeout=timeout,
                           capture_output=True, text=True)
    except subprocess.TimeoutExpired:
        return False
    return r.returncode == 0
