from PIL import Image

from rega import saude

REG = [{"nome": "A", "caixa": [0, 0, 0.25, 1]}, {"nome": "B", "caixa": [0.75, 0, 0.25, 1]}]


def foto(cor_esq, cor_dir, tmp_path, fundo=(128, 128, 128), nome="f.jpg"):
    # cena com fundo neutro (parede/piso) e duas plantas nas pontas
    img = Image.new("RGB", (400, 100), fundo)
    img.paste(Image.new("RGB", (100, 100), cor_esq), (0, 0))
    img.paste(Image.new("RGB", (100, 100), cor_dir), (300, 0))
    p = tmp_path / nome
    img.save(p)
    return str(p)


def test_medir_verde_e_amarelo(tmp_path):
    m = saude.medir_foto(foto((40, 140, 50), (200, 180, 40), tmp_path), REG)
    assert m["A"]["verde"] > 0.9 and m["A"]["amarelo"] < 0.05
    assert m["B"]["amarelo"] > 0.9 and m["B"]["verde"] < 0.05
    assert m["A"]["exg"] > m["B"]["exg"]


def test_alerta_so_apos_dias_confirmacao(tmp_path):
    arq = str(tmp_path / "saude.csv")
    for d in range(5):
        saude.registrar(arq, f"d{d}", "aprendendo", {"A": {"verde": 0.6, "amarelo": 0.02, "exg": 0.3, "brilho": 0.5}}, "")
    saude.registrar(arq, "d5", "autonomo", {"A": {"verde": 0.35, "amarelo": 0.02, "exg": 0.2, "brilho": 0.5}}, "")
    assert saude.avaliar(saude.ler(arq)) == []          # 1 dia só: pode ser a luz
    saude.registrar(arq, "d6", "autonomo", {"A": {"verde": 0.30, "amarelo": 0.12, "exg": 0.2, "brilho": 0.5}}, "")
    alertas = saude.avaliar(saude.ler(arq))
    assert len(alertas) == 1 and "verde caiu" in alertas[0][1]


def test_sem_linha_de_base_nao_alerta(tmp_path):
    arq = str(tmp_path / "saude.csv")
    for d in range(3):
        saude.registrar(arq, f"d{d}", "autonomo", {"A": {"verde": 0.1, "amarelo": 0.5, "exg": 0, "brilho": 0.5}}, "")
    assert saude.avaliar(saude.ler(arq)) == []


def test_luz_de_por_do_sol_nao_vira_amarelo(tmp_path):
    # mesma cena tingida de laranja (sol do fim de tarde): folha verde continua verde
    def laranja(c):
        return tuple(min(255, int(v * k)) for v, k in zip(c, (1.5, 1.05, 0.45)))
    m = saude.medir_foto(foto(laranja((40, 140, 50)), laranja((40, 140, 50)), tmp_path, fundo=laranja((128, 128, 128))), REG)
    assert m["A"]["verde"] > 0.9 and m["A"]["amarelo"] < 0.05
