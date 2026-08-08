# Manual Detalhado de Funcionamento

## 1. Identificacao

- Projeto: Alarme Setor ESP32
- Firmware: `v1.6.4_080826`
- Plataforma: ESP32 com Arduino Framework e PlatformIO
- Interface web: arquivos em SPIFFS
- Aplicativo: Android nativo com WebView

Este documento descreve o comportamento implementado em `src/main.cpp`. Os estados indicados pelo firmware representam a logica interna do ESP32. O GPIO4 envia pulsos para uma central ou circuito externo, mas o projeto nao possui uma entrada de retorno que confirme o estado fisico dessa central.

## 2. Visao Geral

O sistema possui seis entradas de setor. Quando esta armado e qualquer entrada fica em nivel baixo, o rele de alarme do GPIO25 e acionado de forma intermitente. O sistema pode ser armado e desarmado automaticamente por agenda ou armado pelo comando manual de pulso.

```mermaid
flowchart TD
    Boot[Inicializacao] --> Config[Carrega SPIFFS, configuracao e credenciais]
    Config --> WiFi[Conecta ao Wi-Fi ou abre portal]
    WiFi --> Services[Inicia NTP, Web, mDNS e OTA]
    Services --> Loop[Loop principal]
    Loop --> Schedule[Seleciona agenda mensal, semanal ou fallback]
    Schedule -->|Entrada na janela| Arm[Pulso GPIO4 e estado armado]
    Schedule -->|Saida da janela| Disarm[Pulso GPIO4 e estado desarmado]
    Arm --> Monitor[Monitora seis setores]
    Monitor -->|Setor em LOW| Trigger[Disparo GPIO25 intermitente]
    Trigger -->|ACK| Wait[Aguarda sensores normalizarem]
    Trigger -->|Timeout| Reset[Auto-reset do disparo]
```

## 3. Pinagem

| Funcao | GPIO | Configuracao | Estado ativo |
| --- | ---: | --- | --- |
| Rele de pulso para armar/desarmar | 4 | Saida | `HIGH` |
| Rele da buzina/alarme | 25 | Saida | `HIGH` |
| Setor 1 | 32 | `INPUT_PULLUP` | `LOW` |
| Setor 2 | 33 | `INPUT_PULLUP` | `LOW` |
| Setor 3 | 27 | `INPUT_PULLUP` | `LOW` |
| Setor 4 | 13 | `INPUT_PULLUP` | `LOW` |
| Setor 5 | 16 | `INPUT_PULLUP` | `LOW` |
| Setor 6 | 17 | `INPUT_PULLUP` | `LOW` |
| Botao ACK | 5 | `INPUT_PULLUP` | `LOW` |
| Botao reset Wi-Fi | 14 | `INPUT_PULLUP` | `LOW` por 8 s |
| LED de sistema armado | 18 | Saida | `HIGH` |
| LED RGB vermelho | 19 | PWM, anodo comum | PWM invertido |
| LED RGB verde | 23 | PWM, anodo comum | PWM invertido |
| LED RGB azul | 26 | PWM, anodo comum | PWM invertido |
| LED integrado | 2 | Saida | Pisca durante configuracao Wi-Fi |
| LCD SDA | 21 | I2C | - |
| LCD SCL | 22 | I2C | - |

O LCD usado e 20x4 no endereco I2C `0x27`.

## 4. Estados Internos Principais

| Estado | Significado |
| --- | --- |
| `alarmSystemArmed` | O firmware considera o sistema armado |
| `alarmTriggered` | Existe um disparo de setor ativo |
| `pulseActive` | O rele GPIO4 esta em um pulso temporizado |
| `alarmTestActive` | O teste temporizado do GPIO25 esta ativo |
| `waitSensorsNormalizationAfterAck` | Um ACK ocorreu e ainda existe setor aberto |
| `scheduleStateInitialized` | A primeira avaliacao da agenda apos o boot foi realizada |
| `previousInsideArmedWindow` | Resultado anterior da avaliacao da janela de agenda |

## 5. Sequencia de Inicializacao

Ao ligar ou reiniciar, o firmware executa esta sequencia:

1. Inicia a serial em `115200` baud e registra o motivo do reset.
2. Inicia o barramento I2C e o LCD.
3. Configura sensores e botoes com `INPUT_PULLUP`.
4. Configura os dois reles inicialmente em `LOW`.
5. Configura LEDs e canais PWM do RGB.
6. Monta o SPIFFS. Se a montagem falhar, tenta formatar e reiniciar.
7. Cria agendas padrao em RAM.
8. Carrega `/config.json` e sanitiza valores e horarios.
9. Carrega `/auth.json` e garante as credenciais em uso.
10. Tenta conectar ao Wi-Fi pelo WiFiManager.
11. Quando necessario, abre o AP `Alarme_Setor_ESP32`, senha `password`.
12. Se nao conectar em 120 segundos, reinicia o ESP32.
13. Inicia mDNS, OTA LAN, NTP, servidor web e OTA Web.
14. Entra no `loop()`.

Durante a primeira avaliacao da agenda, o firmware sincroniza `alarmSystemArmed` com a janela vigente sem gerar pulso no GPIO4. Isso evita um pulso alternador indevido durante o boot. Como nao existe retorno fisico da central, o estado externo deve estar coerente com a agenda nesse momento.

## 6. Horario e Agenda

### 6.1 Hora

O NTP usa `br.pool.ntp.org`, offset fixo de UTC-3 e atualizacao configurada para 60 segundos. O controle de agenda e reavaliado a cada segundo.

O offset e fixo e nao aplica horario de verao automaticamente.

### 6.2 Estrutura das regras

- Agenda semanal: 7 dias, indices `0..6`, seguindo `tm_wday` (`0` = domingo).
- Agenda mensal: 31 dias, indices internos `0..30`.
- Cada dia possui ate 3 janelas.
- Cada janela possui `enabled`, `arm_time` e `disarm_time`.
- Horarios podem ser enviados como `HH:MM` ou `HH:MM:SS`.

### 6.3 Prioridade

A selecao da agenda diaria segue esta ordem:

1. Regra mensal do dia, se houver pelo menos uma janela habilitada.
2. Regra semanal do dia da semana, se houver pelo menos uma janela habilitada.
3. Horario base, chamado `fallback`.

A fonte ativa e exposta pela API como `monthly`, `weekly` ou `fallback`.

### 6.4 Calculo da janela

- Se armar for antes de desarmar, a janela vale no mesmo dia.
- Se armar for depois de desarmar, a janela atravessa a meia-noite.
- O instante de armar e inclusivo.
- O instante de desarmar e exclusivo.
- Se os dois horarios forem iguais, a janela e considerada inativa.

Exemplo de janela noturna:

- Armar: `22:00:00`
- Desarmar: `06:00:00`
- Ativa de 22:00 ate 05:59:59.

## 7. Armamento e Desarmamento pelo GPIO4

O GPIO4 trabalha em pulso com duracao configuravel entre 1 e 60 segundos. O valor padrao e 5 segundos.

### 7.1 Armamento agendado

Quando a agenda muda de fora para dentro de uma janela:

1. `pulseActive` passa para verdadeiro.
2. O GPIO4 vai para `HIGH`.
3. `alarmSystemArmed` passa para verdadeiro.
4. Violacoes anteriores sao apagadas.
5. Um disparo anterior e cancelado e o GPIO25 vai para `LOW`.
6. O evento e registrado com a fonte da agenda.
7. Ao fim da duracao configurada, o GPIO4 volta para `LOW`.

### 7.2 Desarmamento agendado

Quando a agenda muda de dentro para fora de uma janela:

1. `alarmSystemArmed` passa para falso.
2. Violacoes e bloqueio de normalizacao sao apagados.
3. O GPIO25 e desligado.
4. O GPIO4 vai para `HIGH` e gera o pulso de desarmar.
5. Ao fim da duracao configurada, o GPIO4 volta para `LOW`.

A mesma logica atende regras mensais, semanais e fallback.

### 7.3 Pulso manual

O endpoint `/api/pulse` gera um pulso no GPIO4 e define o estado interno como armado. Tambem limpa violacoes e desliga um disparo existente. Se ja existir um pulso ativo, responde com HTTP `409`.

O comando manual nao e uma funcao separada de desarmar. Ele foi implementado como pulso/teste que marca o sistema como armado.

## 8. Deteccao dos Setores

Os seis sensores sao contatos ativos em `LOW`.

A deteccao de disparo ocorre somente quando:

- `alarmSystemArmed` e verdadeiro;
- `alarmTriggered` e falso;
- nao existe bloqueio aguardando normalizacao apos ACK.

Quando um ou mais setores estao abertos:

1. O primeiro setor encontrado na ordem 1 a 6 inicia o disparo.
2. O setor, GPIO e instante sao registrados.
3. `alarmTriggered` passa para verdadeiro.
4. O GPIO25 e ligado imediatamente.
5. Enquanto o alarme estiver ativo, novos setores abertos sao adicionados a ordem de violacao.

O log de violacoes guarda os seis setores e ordena por instante. Empates sao ordenados pelo numero do setor.

## 9. Buzina e Ciclo do Alarme

O rele GPIO25 e separado do GPIO4. Ele nao confirma armamento ou desarmamento.

Durante um disparo, o GPIO25 alterna entre:

- ligado pelo tempo `cycle_on`, padrao 500 ms;
- desligado pelo tempo `cycle_off`, padrao 500 ms.

Limites aceitos:

| Parametro | Minimo | Maximo | Padrao |
| --- | ---: | ---: | ---: |
| Pulso GPIO4 | 1 s | 60 s | 5 s |
| Ciclo ligado GPIO25 | 100 ms | 5000 ms | 500 ms |
| Ciclo desligado GPIO25 | 100 ms | 5000 ms | 500 ms |
| Timeout do disparo | 10 s | 3600 s | 120 s |

Ao atingir o timeout, o disparo e desligado, mas o sistema permanece armado. Se o setor continuar aberto, ele pode provocar novo disparo no ciclo seguinte.

## 10. Reconhecimento ACK

O reconhecimento pode ocorrer pelo botao GPIO5 ou pela API `/api/ack`.

Quando existe disparo:

1. Desliga o GPIO25.
2. Limpa o latch e a lista de violacoes.
3. Mantem o sistema armado.
4. Verifica todos os sensores.
5. Se algum continua aberto, bloqueia novo disparo.
6. O bloqueio e removido somente depois que todos os sensores voltam para `HIGH`.

Pressionar ACK sem disparo apenas desperta temporariamente o LCD; nao altera o estado armado.

## 11. Testes Manuais

### Teste de setor

`GET /api/test-sector?sector=N` le diretamente o GPIO do setor, independentemente de o sistema estar armado. Retorna setor, GPIO, estado booleano e descricao.

### Teste do rele GPIO25

`GET /api/alarm-test` liga o GPIO25 por 2 segundos. O teste e bloqueado se houver alarme ativo. Um disparo real cancela o modo de teste.

### Teste do GPIO4

`GET /api/pulse` usa a duracao configurada do pulso e marca o sistema como armado.

## 12. Indicadores

### 12.1 LED armado GPIO18

- `HIGH`: sistema armado.
- `LOW`: sistema desarmado.

### 12.2 LED RGB

A prioridade de exibicao e:

1. Alarme disparado: vermelho piscando a cada 400 ms.
2. Pulso GPIO4 ativo: verde piscando.
3. Teste GPIO25 ativo: violeta piscando.
4. Sistema armado: azul fixo.
5. Sistema desarmado: amarelo fixo.

Como o LED e anodo comum, os valores PWM sao invertidos pelo firmware.

### 12.3 LCD 20x4

| Linha | Conteudo normal |
| ---: | --- |
| 1 | Versao do firmware |
| 2 | IP ou `Sem WiFi` |
| 3 | Hora atual |
| 4 | Estado, violacao ou mensagem temporaria |

O backlight fica ligado durante eventos criticos ou pelo tempo solicitado. Fora dessas condicoes, e desligado. A duracao normal de retencao e 8 segundos.

## 13. Wi-Fi e Reset

O WiFiManager tenta usar uma rede previamente salva. Sem conexao, abre o portal:

- SSID: `Alarme_Setor_ESP32`
- Senha: `password`
- IP tipico do AP: `192.168.4.1`

Durante o portal, um sensor aberto gera aviso no LCD e no log, mas nao aciona o rele GPIO25.

Para apagar as credenciais Wi-Fi, mantenha o botao GPIO14 pressionado por 8 segundos. O firmware chama `resetSettings()`, desconecta e reinicia.

## 14. Interface Web e APIs

| Metodo | Rota | Funcao | Autenticacao |
| --- | --- | --- | --- |
| GET | `/` | Painel principal | Nao |
| GET | `/diag` | Pagina de diagnostico | Nao |
| GET | `/api/status` | Estado em tempo real | Nao |
| GET | `/api/config` | Configuracao e agendas | Nao |
| GET | `/api/diag` | Diagnostico JSON | Nao |
| GET | `/api/events` | Ultimos eventos | Nao |
| POST | `/api/config/update` | Atualiza fallback e temporizacoes | Basic Auth |
| POST | `/api/schedule` | Atualiza agendas | Basic Auth |
| GET | `/api/pulse` | Pulso manual GPIO4 | Basic Auth |
| GET | `/api/test-sector` | Leitura de um setor | Basic Auth |
| GET | `/api/alarm-test` | Teste GPIO25 | Basic Auth |
| GET | `/api/ack` | Reconhece o alarme | Basic Auth |
| GET/POST | `/update` | OTA Web | Basic Auth |

As respostas de estado e paginas usam cabecalhos para evitar cache.

Se `index.html` ou `diag.html` nao existir no SPIFFS, o firmware entrega uma pagina minima de emergencia compilada no proprio binario.

## 15. Credenciais e OTA

- Painel/API: `admin` / `admin`.
- OTA Web: `admin` / `admin`.
- OTA LAN hostname: `ota_alarme_esp32`.
- OTA LAN: senha aleatoria de 16 caracteres, persistida em `/auth.json`.

As credenciais ativas sao exibidas na serial durante o boot. Nao exponha o ESP32 diretamente a Internet usando `admin/admin`.

## 16. Persistencia

### `/config.json`

Armazena:

- horarios fallback;
- duracao do pulso;
- tempos ligado/desligado do GPIO25;
- timeout;
- agenda semanal;
- agenda mensal.

O carregamento aceita o formato atual com `windows` e o formato antigo com uma janela por dia.

### `/auth.json`

Armazena credenciais do painel, OTA Web e OTA LAN. O firmware sempre restabelece `admin/admin` para painel e OTA Web. A senha OTA LAN e preservada ou gerada se estiver vazia.

### Log de eventos

O log e circular, possui 40 entradas e fica somente em RAM. Ele e perdido ao reiniciar. Cada entrada guarda uptime, hora textual e mensagem.

### Aviso sobre `uploadfs`

O comando `pio run --target uploadfs` grava uma imagem completa do SPIFFS gerada a partir de `data/`. Isso pode apagar `/config.json` e `/auth.json`, pois esses arquivos sao criados em execucao e nao fazem parte da imagem. Depois de atualizar o SPIFFS, confirme novamente agenda, parametros e senha OTA LAN.

## 17. Aplicativo Android

O aplicativo em `android-app/` abre a mesma interface web em uma WebView. Ele salva localmente:

- endereco/IP do ESP32;
- usuario;
- senha.

O celular deve estar na mesma rede do ESP32 ou conectado ao AP do dispositivo. O aplicativo nao replica a logica do alarme; toda a decisao permanece no firmware.

## 18. Build, Upload e Monitor Serial

```powershell
# Compilar firmware
pio run

# Enviar SPIFFS
pio run --target uploadfs

# Enviar firmware
pio run --target upload

# Abrir monitor serial
pio device monitor --baud 115200
```

No VS Code, use `PIO: Upload Completo (FS + FW)` para enviar primeiro o SPIFFS e depois o firmware.

## 19. Procedimento de Teste Recomendado

1. Ligue o equipamento com todos os setores fechados.
2. Confirme versao, IP e hora no LCD/painel.
3. Confira a fonte da agenda e a janela ativa.
4. Configure uma janela curta de teste.
5. Na entrada da janela, confirme pulso no GPIO4, LED azul e estado `ARMADO`.
6. Abra cada setor individualmente e confirme setor, GPIO e disparo do GPIO25.
7. Pressione ACK com o setor ainda aberto e confirme que nao ocorre redisparo imediato.
8. Feche o setor, abra novamente e confirme novo disparo.
9. Aguarde a saida da janela e confirme novo pulso no GPIO4 e estado `DESARMADO`.
10. Teste uma regra mensal no mesmo dia e confirme que ela prevalece sobre a semanal.
11. Reinicie dentro de uma janela e confirme sincronizacao sem pulso GPIO4.
12. Consulte `/diag` e `/api/events` para validar os registros.

## 20. Limitacoes Importantes

- Nao existe entrada de feedback da central externa; o ESP32 nao confirma fisicamente se o pulso GPIO4 foi aceito.
- A sincronizacao no boot nao gera pulso e presume que a central externa ja esta coerente com a agenda.
- O fuso e UTC-3 fixo, sem ajuste automatico de horario de verao.
- O log de eventos nao e persistente.
- O auto-reset pode ser seguido de novo disparo se o sensor permanecer aberto.
- O pulso manual define o estado interno como armado; nao existe endpoint manual separado para desarmar.
- Atualizar o SPIFFS pode remover configuracoes criadas em execucao.
