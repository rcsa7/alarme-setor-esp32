# Alarme Setor ESP32 (PlatformIO)

Migracao do projeto original `Alarme_Setor_ESP32_v1.5.ino` para estrutura PlatformIO.

## Manual de agendamento

Consulte o [manual de agendamento](MANUAL_AGENDAMENTO.md) para entender a configuracao base, as regras semanal e mensal, a ordem de prioridade e o comportamento na virada da meia-noite.

## Requisitos

- VS Code
- Extensao PlatformIO IDE
- Placa ESP32

## Build e Upload

1. Abra a pasta deste projeto no VS Code.
2. No PlatformIO, selecione o ambiente `esp32dev`.
3. Execute:
   - Build: `PlatformIO: Build`
   - Upload: `PlatformIO: Upload`
   - Upload SPIFFS (paginas web): `pio run -t uploadfs`
   - Monitor serial: `PlatformIO: Serial Monitor`

## Estrutura

- `platformio.ini`: configuracao de build
- `src/main.cpp`: firmware principal
- `data/index.html`: painel web do ESP32
- `android-app/`: app Android nativo (WebView) para instalar no celular

## App Android

Foi adicionado um projeto Android nativo em `android-app/` para abrir o painel do ESP32 em um aplicativo instalavel.

- APK de debug gerado em `android-app/app/build/outputs/apk/debug/app-debug.apk`
- O app salva IP/URL e credenciais do painel no proprio celular
- Na primeira abertura, pode usar o atalho para `http://192.168.4.1` quando o ESP32 estiver em modo AP

## Changelog

### v1.4-pio

- Versao de firmware atualizada para `v1.4-pio`.
- Backlight do LCD ajustado para comportamento por evento, em vez de permanecer ligado continuamente.
- Backlight acionado nos eventos de pulso manual, teste manual do rele de alarme, disparo de alarme e configuracao Wi-Fi.
- Mensagens temporarias no LCD adicionadas para eventos de pulso manual e teste de rele, com retorno automatico para a tela de status.
- Fluxo web de teste de pulso (`/api/pulse`) e teste de rele (`/api/alarm-test`) validado com atualizacao visual no LCD.

## Observacoes

- Sistema de arquivos configurado para SPIFFS.
- Interface web servida a partir de `data/index.html` e `data/diag.html`.
- WiFiManager habilitado para provisionamento Wi-Fi.
- OTA web em `/update` (principal) e diagnostico em `/diag`.
- Rotas criticas (`/update`, `/api/config/update`, `/api/pulse`, `/api/alarm-test`, `/api/ack`) exigem autenticacao Basic.
- Credenciais web fixas para controle e OTA web: user=`admin` e pass=`admin`.
- Agendamento semanal (7 dias) e mensal (1..31) com horarios independentes por dia.
- Funcoes rapidas no painel web para aplicar horarios em lote: semana inteira, dias uteis, fim de semana, mes inteiro e limpar mes.
- Credenciais de controle e OTA sao salvas em `/auth.json` no SPIFFS.
- No primeiro boot (ou se `/auth.json` estiver ausente), senhas fortes sao geradas automaticamente e exibidas no monitor serial.
