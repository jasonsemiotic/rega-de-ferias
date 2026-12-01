"""Mesmo cálculo do padrão que a placa faz (ferias.h: ferComputePlan), em Python.

Serve para conferir/prever o plano no computador a partir do
/aprendizado.csv baixado da placa, e para os testes automáticos.
"""
import math
from statistics import median

MIN_AMOSTRAS = 2


def ler_amostras(texto):
    """Lê o CSV da placa (data_hora;epoch;vaso;ml;umid_antes;umid_depois;fonte;et0)."""
    out = []
    linhas = [l for l in texto.splitlines() if l.strip()]
    for l in linhas[1:]:
        c = l.split(";")
        if len(c) < 7:
            continue
        out.append({
            "epoch": int(c[1] or 0), "vaso": int(c[2]), "ml": int(c[3] or 0),
            "antes": float(c[4]) if c[4] else None,
            "depois": float(c[5]) if c[5] else None,
            "fonte": c[6],
        })
    return out


def _arred10(x):
    return int(x + 5) // 10 * 10


def calcular_plano(amostras, inicio, dias, n_vasos=3):
    dias = max(1, min(dias, 31))
    plano = {}
    for v in range(1, n_vasos + 1):
        a = [s for s in amostras if s["vaso"] == v and s["ml"] > 0 and (not s["epoch"] or s["epoch"] >= inicio)]
        antes = [s["antes"] for s in a if s["antes"] is not None]
        depois = [s["depois"] for s in a if s["depois"] is not None]
        if len(a) < MIN_AMOSTRAS or not antes or not depois:
            plano[v] = {"valido": False, "amostras": len(a)}
            continue
        por_dia = [0] * dias
        for s in a:
            if s["epoch"] and s["epoch"] >= inicio:
                d = (s["epoch"] - inicio) // 86400
                if d < dias:
                    por_dia[d] += s["ml"]
        total = sum(s["ml"] for s in a)
        seco = min(max(median(antes), 10), 85)
        meta = min(max(median(depois), seco + 8), 95)
        tipica = median([s["ml"] for s in a])
        pulso = min(max(_arred10(tipica / 3), 50), 1000)
        media_dia = total // dias
        folga = max(max(por_dia) * 1.5, media_dia * 2.0)
        max_pulsos = min(max(math.ceil(folga / pulso), 2), 20)
        plano[v] = {
            "valido": True, "amostras": len(a),
            "regar_abaixo": int(seco + 0.5), "meta": int(meta + 0.5),
            "pulso_ml": pulso, "max_pulsos": max_pulsos,
            "media_ml_dia": media_dia, "tipica_ml": int(tipica),
            "ml_por_dia": por_dia,
        }
    return plano


def fator_clima(et0_hoje, et0_base, minimo=0.6, maximo=1.6):
    if et0_base <= 0.1 or et0_hoje <= 0:
        return 1.0
    return min(max(et0_hoje / et0_base, minimo), maximo)


def texto_plano(plano, nomes):
    linhas = ["Padrão calculado:"]
    for v, p in plano.items():
        nome = nomes[v - 1] if v - 1 < len(nomes) else f"Vaso {v}"
        if not p["valido"]:
            linhas.append(f"- {nome}: só {p['amostras']} rega(s), pouco para aprender")
            continue
        linhas.append(
            f"- {nome}: {p['amostras']} regas (típica {p['tipica_ml']} mL) -> regar abaixo de {p['regar_abaixo']}%, "
            f"meta {p['meta']}%, pulso {p['pulso_ml']} mL, até {p['max_pulsos']} pulsos/dia, "
            f"média {p['media_ml_dia']} mL/dia. Por dia: {p['ml_por_dia']}")
    return "\n".join(linhas)
