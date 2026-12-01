from rega import aprendizado

INICIO = 1_764_000_000  # epoch do início do aprendizado
DIA = 86400


def csv_de(amostras):
    linhas = ["data_hora;epoch;vaso;ml;umid_antes;umid_depois;fonte;et0"]
    for ep, vaso, ml, a, d in amostras:
        linhas.append(f"x;{ep};{vaso};{ml};{a};{d};botao;3.5")
    return "\n".join(linhas) + "\n"


def test_plano_semana_tipica():
    # floreira 1 regada a cada 2 dias com ~900 mL, quando chegava a ~38 %
    am = [(INICIO + d * DIA + 3600, 1, ml, a, dep)
          for d, ml, a, dep in [(0, 900, 38, 66), (2, 1000, 40, 68), (4, 900, 37, 65), (6, 800, 39, 64)]]
    # vaso lyrata: 2 regas de 400 mL
    am += [(INICIO + 1 * DIA, 3, 400, 29, 52), (INICIO + 5 * DIA, 3, 400, 31, 54)]
    plano = aprendizado.calcular_plano(aprendizado.ler_amostras(csv_de(am)), INICIO, 7)

    p1 = plano[1]
    assert p1["valido"]
    assert p1["regar_abaixo"] == 39          # mediana de 37, 38, 39, 40 = 38,5 -> 39
    assert p1["meta"] == 66                  # mediana de 64..68 = 65,5 -> 66
    assert p1["pulso_ml"] == 300             # 900 / 3
    assert p1["media_ml_dia"] == 3600 // 7
    assert p1["max_pulsos"] == 5             # 1000 * 1,5 / 300 = 5
    assert p1["ml_por_dia"] == [900, 0, 1000, 0, 900, 0, 800]

    assert not plano[2]["valido"]            # sem regas: mantém valores atuais
    assert plano[3]["valido"] and plano[3]["pulso_ml"] == 130 and plano[3]["max_pulsos"] == 5


def test_meta_sempre_acima_do_limite():
    am = [(INICIO + 10, 1, 300, 50, 52), (INICIO + DIA, 1, 300, 50, 51)]
    p = aprendizado.calcular_plano(aprendizado.ler_amostras(csv_de(am)), INICIO, 7)[1]
    assert p["meta"] >= p["regar_abaixo"] + 8
    assert p["pulso_ml"] == 100 and p["max_pulsos"] >= 2


def test_ignora_amostras_antigas_e_sem_ml():
    am = [(INICIO - DIA, 1, 900, 30, 60), (INICIO + 10, 1, 0, 30, 60), (INICIO + 20, 1, 600, 40, 60)]
    p = aprendizado.calcular_plano(aprendizado.ler_amostras(csv_de(am)), INICIO, 7)[1]
    assert not p["valido"] and p["amostras"] == 1


def test_fator_clima_limites():
    assert aprendizado.fator_clima(4.0, 4.0) == 1.0
    assert aprendizado.fator_clima(10.0, 4.0) == 1.6
    assert aprendizado.fator_clima(1.0, 4.0) == 0.6
    assert aprendizado.fator_clima(3.0, 0) == 1.0
