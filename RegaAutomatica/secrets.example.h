// Copie este arquivo para "secrets.h" (na mesma pasta) e preencha.
// O secrets.h está no .gitignore, então sua senha não vai para o GitHub.
//
// Se o secrets.h não existir ou o Wi-Fi não conectar, a placa cria a
// rede "RegaAutomatica" (senha "rega12345") e o painel fica em
// http://192.168.4.1 . A rega funciona normalmente mesmo sem Wi-Fi.
#pragma once

#define WIFI_SSID     "nome-da-sua-rede"
#define WIFI_PASSWORD "senha-da-sua-rede"

// Senha para atualizar o firmware pelo Wi-Fi (OTA). Deixe "" para sem senha.
#define OTA_PASSWORD  "troque-esta-senha"

// ---------------- Telegram (opcional, recomendado) ----------------
// 1. No Telegram, fale com @BotFather, envie /newbot e copie o token.
// 2. Grave o programa com o token e CHAT_ID vazio, mande qualquer
//    mensagem para o seu bot: ele responde com o seu chat_id.
// 3. Coloque o chat_id abaixo e grave de novo.
#define TELEGRAM_BOT_TOKEN ""   // ex: "123456789:AAH...xyz"
#define TELEGRAM_CHAT_ID   ""   // ex: "987654321"

// ---------------- Aviso se a placa sumir (opcional) ----------------
// Crie um check grátis em https://healthchecks.io (período 1 h, tolerância
// 2 h) e cole a URL de ping. Se a placa ficar sem energia/internet, o site
// avisa por e-mail ou Telegram.
#define HEALTHCHECK_URL    ""   // ex: "https://hc-ping.com/uuid..."
