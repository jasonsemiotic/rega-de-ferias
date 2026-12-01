"""Clima da região pela Open-Meteo (grátis, sem chave).

ET0 (evapotranspiração de referência, FAO-56) resume em um número quanto
calor, sol, vento e ar seco "puxam" de água das plantas. A placa compara a
ET0 de hoje com a média da semana de aprendizado e ajusta a água.

Além disso guardamos as condições do momento (temperatura, umidade do ar,
nuvens, sol, vento...) junto de cada foto e no histórico, para cruzar o
clima com a umidade da terra e a aparência das folhas.
"""
import requests

URL = "https://api.open-meteo.com/v1/forecast"

# (chave interna, nome da coluna no CSV, variável Open-Meteo)
DIARIO = [
    ("et0", "et0_mm", "et0_fao_evapotranspiration"),
    ("tmax", "temp_max_c", "temperature_2m_max"),
    ("tmin", "temp_min_c", "temperature_2m_min"),
    ("chuva", "chuva_dia_mm", "precipitation_sum"),
    ("prob_chuva", "prob_chuva_%", "precipitation_probability_max"),
    ("umidade_ar", "umid_ar_media_%", "relative_humidity_2m_mean"),
    ("umidade_ar_min", "umid_ar_min_%", "relative_humidity_2m_min"),
    ("radiacao_dia", "radiacao_dia_mj_m2", "shortwave_radiation_sum"),
    ("uv_max", "uv_max", "uv_index_max"),
    ("sol_h", "horas_de_sol", "sunshine_duration"),
    ("vento_max", "vento_max_kmh", "wind_speed_10m_max"),
    ("vpd_max", "vpd_max_kpa", "vapour_pressure_deficit_max"),
]
AGORA = [
    ("temp", "temp_agora_c", "temperature_2m"),
    ("sensacao", "sensacao_c", "apparent_temperature"),
    ("umid", "umid_ar_agora_%", "relative_humidity_2m"),
    ("orvalho", "ponto_orvalho_c", "dew_point_2m"),
    ("chuva_agora", "chuva_agora_mm", "precipitation"),
    ("nuvens", "nuvens_%", "cloud_cover"),
    ("vento", "vento_kmh", "wind_speed_10m"),
    ("radiacao", "radiacao_w_m2", "shortwave_radiation"),
    ("uv", "uv_agora", "uv_index"),
    ("vpd", "vpd_kpa", "vapour_pressure_deficit"),
]
# Colunas na ordem em que vão para os CSVs
COLUNAS = [c for _, c, _ in AGORA] + [c for _, c, _ in DIARIO]


def previsao_hoje(lat, lon, fuso="America/Sao_Paulo"):
    r = requests.get(URL, params={
        "latitude": lat, "longitude": lon, "timezone": fuso, "forecast_days": 1,
        "daily": ",".join(v for _, _, v in DIARIO),
        "current": ",".join(v for _, _, v in AGORA),
    }, timeout=20)
    r.raise_for_status()
    j = r.json()
    d, a = j["daily"], j.get("current", {})
    out = {"data": d["time"][0], "hora_clima": a.get("time", "")}
    for k, _, v in DIARIO:
        x = (d.get(v) or [None])[0]
        out[k] = None if x is None else float(x)
    for k, _, v in AGORA:
        x = a.get(v)
        out[k] = None if x is None else float(x)
    if out["sol_h"] is not None:
        out["sol_h"] = round(out["sol_h"] / 3600, 1)  # a API devolve segundos
    for k in ("et0", "tmax", "chuva"):  # usados pela placa: nunca vazios
        out[k] = out[k] or 0.0
    return out


def valores_csv(c):
    """Lista de valores (na ordem de COLUNAS) para gravar no CSV; vazio se sem dado."""
    c = c or {}
    chaves = [k for k, _, _ in AGORA] + [k for k, _, _ in DIARIO]
    return ["" if c.get(k) is None else c[k] for k in chaves]
