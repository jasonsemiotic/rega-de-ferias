"""Captura da câmera Wi-Fi (RTSP) com ffmpeg."""
import shutil
import subprocess


def ffmpeg_ok():
    return shutil.which("ffmpeg") is not None


def foto(rtsp, destino, timeout=30):
    """Salva um quadro da câmera em JPEG. Retorna True se deu certo."""
    cmd = ["ffmpeg", "-y", "-loglevel", "error", "-rtsp_transport", "tcp", "-i", rtsp,
           "-frames:v", "1", "-q:v", "2", str(destino)]
    try:
        return subprocess.run(cmd, timeout=timeout).returncode == 0
    except subprocess.TimeoutExpired:
        return False


def iniciar_video(rtsp, destino, segundos):
    """Começa a gravar em segundo plano (sem recodificar). Retorna o processo."""
    cmd = ["ffmpeg", "-y", "-loglevel", "error", "-rtsp_transport", "tcp", "-i", rtsp,
           "-t", str(int(segundos)), "-c:v", "copy", "-an", "-movflags", "+faststart", str(destino)]
    return subprocess.Popen(cmd)
