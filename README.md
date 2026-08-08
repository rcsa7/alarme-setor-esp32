# Alarme Setor ESP32 v1.6.4

Sistema de alarme para ESP32 com seis setores, acionamento por agenda, painel web em SPIFFS, LCD 20x4, OTA e aplicativo Android.

Versao do firmware: `v1.6.4_080826`.

Documentacao tecnica completa: [MANUAL_FUNCIONAMENTO.md](MANUAL_FUNCIONAMENTO.md).

## Hardware

| Funcao | GPIO | Logica |
| --- | ---: | --- |
| Rele de pulso para armar/desarmar | 4 | `HIGH` aciona |
| Rele da buzina de alarme | 25 | `HIGH` aciona |
| Sensores dos setores 1 a 6 | 32, 33, 27, 13, 16, 17 | `LOW` indica setor aberto |
| Botao ACK | 5 | `LOW` ao pressionar |
| Reset Wi-Fi | 14 | manter pressionado por 8 segundos |
| LED de sistema armado | 18 | `HIGH` quando armado |
| LED RGB anodo comum | 19, 23, 26 | indicacao local |
| LCD I2C 20x4 | SDA 21, SCL 22 | endereco `0x27` |

## Agendamento

- Agenda semanal com sete dias e agenda mensal com os dias 1 a 31.
- Cada dia aceita ate tres janelas independentes de armar/desarmar.
- A regra mensal tem prioridade sobre a semanal no mesmo dia.
- Quando nao existe regra mensal ou semanal habilitada para o dia, o horario base (fallback) e usado.
- Janelas que atravessam a meia-noite sao aceitas, por exemplo, armar `22:00` e desarmar `06:00`.
- Ao entrar em uma janela, o GPIO4 gera um pulso e o sistema fica armado.
- Ao sair de uma janela, o GPIO4 gera outro pulso e o sistema fica desarmado.
- A duracao do pulso e configuravel no painel web.
- No boot, o estado interno e sincronizado com a janela vigente sem gerar pulso no GPIO4.

O GPIO25 nao e usado para confirmar armamento ou desarmamento. Ele e acionado somente por violacao de setor enquanto o sistema esta armado ou pelo teste manual do rele de alarme.

## Painel Web

O painel mostra hora, estado do sistema, alarme, fonte da agenda, janela ativa e estado dos seis setores. Tambem permite:

- configurar fallback, ciclos e timeout do alarme;
- editar agendas semanal e mensal;
- aplicar horarios em lote para semana, dias uteis, fim de semana ou mes;
- testar setores, pulso GPIO4 e rele GPIO25;
- reconhecer/silenciar o alarme;
- consultar diagnostico em `/diag` e eventos em `/api/events`;
- atualizar o firmware pela pagina `/update`.

## Credenciais

- Painel e API de controle: usuario `admin`, senha `admin`.
- OTA Web em `/update`: usuario `admin`, senha `admin`.
- OTA LAN/Arduino IDE: senha aleatoria persistida em `/auth.json` e exibida no monitor serial durante o boot.
- Access point de configuracao: SSID `Alarme_Setor_ESP32`, senha `password`.

As credenciais `admin/admin` sao adequadas apenas para rede local confiavel. Nao exponha o ESP32 diretamente a Internet.

## Build e Upload

Requisitos: VS Code, extensao PlatformIO IDE, cabo USB e ambiente `esp32dev`.

```powershell
# Compilar
pio run

# Enviar primeiro as paginas e depois o firmware
pio run --target uploadfs
pio run --target upload

# Monitor serial
pio device monitor --baud 115200
```

No VS Code, a tarefa `PIO: Upload Completo (FS + FW)` executa `uploadfs` e `upload` nessa ordem. O upload do SPIFFS e necessario sempre que arquivos da pasta `data/` forem alterados.

## Aplicativo Android

O projeto em `android-app/` abre o painel em uma WebView e salva IP/URL e credenciais no aparelho.

- APK debug: `android-app/app/build/outputs/apk/debug/app-debug.apk`.
- APK release: `android-app/app/build/outputs/apk/release/app-release.apk`.
- No modo AP, use o atalho para `http://192.168.4.1`.

Consulte `android-app/README.md` para os requisitos de compilacao e assinatura.

## Arquivos Principais

- `src/main.cpp`: firmware.
- `data/index.html`: painel web.
- `data/diag.html`: pagina de diagnostico.
- `platformio.ini`: placa, bibliotecas, SPIFFS e velocidade serial.
- `android-app/`: aplicativo Android.

## Changelog

### v1.6.4_080826 - Estavel

- Pulso GPIO4 ao armar e ao desarmar pelas agendas semanal e mensal.
- Sincronizacao da agenda no boot sem pulso indevido.
- Ate tres janelas por dia nas agendas.
- Prioridade mensal, agenda semanal e fallback documentados.
- Painel web, diagnostico, OTA, LCD, setores e aplicativo Android consolidados.

### v1.4-pio

- Backlight do LCD acionado por eventos.
- Mensagens temporarias no LCD.
- Testes web dos reles GPIO4 e GPIO25.
