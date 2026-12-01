"""Opcional: pede ao Claude uma avaliação da foto diária (precisa de ANTHROPIC_API_KEY)."""
import base64
import json

PROMPT = (
    "Você é um especialista em plantas de interior. A foto mostra, da esquerda para a direita: {vasos}. "
    "As plantas são: floreiras com marantas-charuto (Calathea lutea, ~100 cm) e Ficus elastica (~60 cm); "
    "vaso com 3 Ficus lyrata (~50 cm). Avalie sinais de falta ou excesso de água, folhas amareladas, "
    "murchas, queimadas, enroladas ou caídas, e pragas visíveis. Responda SOMENTE com JSON no formato "
    '{{"vasos": [{{"nome": "...", "estado": "ok|atencao|problema", "observacao": "uma frase em português"}}], '
    '"resumo": "uma frase em português"}}'
)


def avaliar_foto(caminho, nomes_vasos, modelo="claude-opus-5-5"):
    import anthropic

    with open(caminho, "rb") as f:
        dados = base64.standard_b64encode(f.read()).decode("utf-8")
    client = anthropic.Anthropic()
    resp = client.beta.messages.create(
        model=modelo,
        max_tokens=2000,
        betas=["server-side-fallback-2026-07-01"],
        fallbacks="default",  # se o modelo recusar, o servidor tenta outro automaticamente
        messages=[{"role": "user", "content": [
            {"type": "image", "source": {"type": "base64", "media_type": "image/jpeg", "data": dados}},
            {"type": "text", "text": PROMPT.format(vasos=", ".join(nomes_vasos))},
        ]}],
    )
    if resp.stop_reason == "refusal":
        return None
    texto = "".join(b.text for b in resp.content if b.type == "text").strip()
    ini, fim = texto.find("{"), texto.rfind("}")
    if ini < 0 or fim < 0:
        return None
    try:
        return json.loads(texto[ini:fim + 1])
    except json.JSONDecodeError:
        return None


def texto_telegram(res):
    icones = {"ok": "✅", "atencao": "⚠️", "problema": "🛑"}
    linhas = ["🔎 Avaliação da foto (Claude):"]
    for v in res.get("vasos", []):
        linhas.append(f"{icones.get(v.get('estado'), '•')} {v.get('nome')}: {v.get('observacao')}")
    if res.get("resumo"):
        linhas.append(res["resumo"])
    return "\n".join(linhas)
