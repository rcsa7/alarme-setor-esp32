# Manual de agendamento do Alarme Setor ESP32

Este manual descreve a configuracao base, os agendamentos semanal e mensal e a ordem usada pelo firmware para escolher os horarios de armar e desarmar.

## Hardware e pinagem

| GPIO | Direcao | Funcao | Observacao |
| --- | --- | --- | --- |
| `2` | Saida | LED de status da placa | LED integrado |
| `4` | Saida | Rele de pulso/teste | `HIGH` aciona e `LOW` mantem em repouso |
| `25` | Saida | Rele da buzina de alarme | `HIGH` aciona e `LOW` mantem em repouso |
| `32` | Entrada | Sensor do setor 1 | Entrada do sensor de abertura |
| `33` | Entrada | Sensor do setor 2 | Entrada do sensor de abertura |
| `27` | Entrada | Sensor do setor 3 | Entrada do sensor de abertura |
| `13` | Entrada | Sensor do setor 4 | Entrada do sensor de abertura |
| `16` | Entrada | Sensor do setor 5 | Entrada do sensor de abertura |
| `17` | Entrada | Sensor do setor 6 | Entrada do sensor de abertura |
| `5` | Entrada | Botao fisico de reconhecimento (ACK) | Contato normalmente aberto com `INPUT_PULLUP` |
| `14` | Entrada | Botao de reset do Wi-Fi | Contato normalmente aberto com `INPUT_PULLUP` |
| `18` | Saida | LED de sistema armado | Indicacao local de estado |
| `19` | Saida PWM | LED RGB vermelho | LED RGB anodo comum, fio branco |
| `23` | Saida PWM | LED RGB verde | LED RGB anodo comum, fio preto |
| `26` | Saida PWM | LED RGB azul | LED RGB anodo comum, fio verde |
| `21` | I2C SDA | LCD 20x4 | LCD no endereco `0x27` |
| `22` | I2C SCL | LCD 20x4 | LCD no endereco `0x27` |

Observacoes importantes:

- o GPIO34 nao esta habilitado nem configurado no firmware atual;
- o GPIO15 tambem nao e usado para autoteste no firmware atual;
- nunca aplique `5 V` ou `12 V` diretamente em um GPIO do ESP32;
- o LCD usa barramento I2C em `SDA=21` e `SCL=22`;
- o LED RGB e do tipo anodo comum;
- o firmware oferece interface web, atualizacao OTA, agendamento semanal e mensal, atualizacao de estado em tempo real e acionamento do backlight do LCD por evento.

## Tipos de agendamento

### Configuracao base (fallback)

A configuracao base possui um horario para armar e outro para desarmar. Quando habilitada, ela e usada automaticamente se nao existir regra mensal nem semanal ativa para a data atual.

A opcao **Habilitar configuracao base** permite desligar completamente o fallback. Se a base estiver desligada e nao houver regra mensal ou semanal ativa para o dia, a fonte exibida sera `none` e o alarme permanecera desarmado.

A opcao **Priorizar configuracao base** pode forcar esses horarios mesmo quando existem regras semanal ou mensal ativas. Ela so fica disponivel quando a base esta habilitada e nao apaga nem altera as demais regras.

### Agendamento semanal

Existem sete dias independentes, cada um com ate tres intervalos. Cada intervalo possui:

- uma opcao para ativar ou desativar;
- um horario para armar;
- um horario para desarmar.

Os intervalos semanais ativos valem para todas as ocorrencias daquele dia da semana, exceto quando algum intervalo mensal ativo tiver prioridade para a data atual.

Se mais de um intervalo estiver ativo no mesmo dia, o alarme sera armado em cada janela configurada. Fora dessas janelas, permanecera desarmado.

### Agendamento mensal

Existem 31 dias independentes, cada um com ate tres intervalos. Cada intervalo tambem possui ativacao e horarios proprios.

Uma regra mensal ativa vale para o numero do dia em todos os meses. Por exemplo, a regra do dia 15 sera considerada em todo dia 15.

Basta um intervalo mensal estar habilitado para a fonte mensal ser escolhida naquele dia. Nesse caso, os intervalos semanais e a base nao completam os periodos que ficaram sem cobertura.

## Ordem de prioridade

### Priorizar configuracao base desabilitada

O firmware escolhe uma unica fonte nesta ordem:

1. regra mensal ativa para o dia atual;
2. regra semanal ativa para o dia da semana atual;
3. configuracao base, quando habilitada e nenhuma das anteriores estiver ativa;
4. nenhuma fonte (`none`), quando a base estiver desligada.

Depois de escolher a fonte, todos os intervalos ativos daquele dia sao avaliados. Por exemplo, uma segunda-feira pode armar das `08:00` as `12:00` e novamente das `18:00` as `23:00`.

A prioridade seleciona a fonte para o dia inteiro, nao apenas para o horario de cada intervalo. Portanto, se o dia 15 possuir somente um intervalo mensal das `18:00` as `22:00`, a regra semanal nao sera usada antes das `18:00` nem depois das `22:00`.

| Regra mensal de hoje | Regra semanal de hoje | Fonte utilizada |
| --- | --- | --- |
| Ativa | Ativa ou inativa | Mensal |
| Inativa | Ativa | Semanal |
| Inativa | Inativa | Configuracao base habilitada ou `none` |

### Priorizar configuracao base habilitada

Somente os horarios da configuracao base sao usados. Esta opcao e ignorada quando a base esta desabilitada. As regras semanal e mensal:

- permanecem salvas;
- podem continuar marcadas como ativas na interface;
- nao sao executadas enquanto a prioridade da base estiver habilitada;
- voltam a participar da selecao quando a prioridade for desabilitada.

Portanto, nao ha dois agendamentos executando simultaneamente nem conflito de acionamentos.

## Exemplos

### Dois intervalos na mesma segunda-feira

- Intervalo semanal 1: `08:00` ate `12:00`.
- Intervalo semanal 2: `18:00` ate `23:00`.
- Intervalo semanal 3: desabilitado.

Resultado: o sistema arma e desarma em cada uma das duas janelas. O periodo entre `12:00` e `18:00` permanece desarmado.

### Intervalos sobrepostos

- Intervalo 1: `08:00` ate `14:00`.
- Intervalo 2: `12:00` ate `18:00`.

Resultado: como pelo menos um intervalo esta ativo durante todo o periodo, o sistema permanece armado continuamente das `08:00` ate `18:00`.

### Mensal e semanal ativas no mesmo dia

- Configuracao base: `22:00` ate `06:00`.
- Sexta-feira: `21:00` ate `07:00`.
- Dia 15: `23:00` ate `05:00`.
- Hoje: sexta-feira, dia 15.
- Prioridade da base: desabilitada.

Resultado: a regra mensal do dia 15 e usada, das `23:00` ate `05:00`.

### Regras em dias diferentes

- Segunda-feira ativa.
- Quarta-feira ativa.
- Nenhuma regra mensal ativa.

Na segunda-feira, somente a regra de segunda e considerada. Na quarta-feira, somente a regra de quarta e considerada. Nos outros dias, a configuracao base e usada. Nao existe conflito entre regras de datas diferentes.

Se a configuracao base estiver desabilitada, nos outros dias a fonte sera `none` e o sistema permanecera desarmado.

### Base prioritaria

- Segunda-feira e dia 15 possuem regras ativas.
- Prioridade da base: habilitada.

Resultado: a configuracao base e usada em todos os dias. As regras de segunda-feira e do dia 15 continuam armazenadas, mas ficam temporariamente ignoradas.

## Janelas de horario

O horario de armar e inclusivo; o horario de desarmar encerra a janela.

- `08:00` ate `18:00`: armado a partir de `08:00` e desarmado a partir de `18:00`.
- `22:00` ate `06:00`: janela atravessa a meia-noite; fica armado entre `22:00` e `23:59:59`, e entre `00:00` e `05:59:59`.
- Horarios iguais, como `08:00` ate `08:00`, produzem uma janela invalida e o sistema nao permanece armado por ela.

Um intervalo habilitado com horarios iguais ainda conta para a escolha da fonte mensal ou semanal, embora nao arme o sistema. Para permitir que a fonte seguinte seja usada, desabilite esse intervalo.

O disparo programado para armar e verificado uma vez por segundo e comparado por hora e minuto. O firmware impede repeticoes durante o mesmo minuto.

## Atencao na virada da meia-noite

A fonte ativa e recalculada usando a data corrente. Quando chega `00:00`, passa a valer a regra do novo dia.

Exemplo:

- segunda-feira: `22:00` ate `06:00`;
- terca-feira: `23:00` ate `05:00`.

O sistema usa a regra de segunda ate `23:59:59`. A partir de `00:00`, avalia a janela da regra de terca. Como `00:00` pertence a janela `23:00` ate `05:00`, permanece armado. Se a regra de terca nao incluir `00:00`, o sistema podera desarmar na virada do dia.

## Falha ou ausencia de data valida

Se o ESP32 ainda nao possuir uma data valida do servidor NTP, o firmware nao seleciona regras semanais ou mensais:

- com a configuracao base habilitada, usa a fonte `fallback`;
- com a configuracao base desabilitada, usa a fonte `none` e permanece desarmado.

## Monitoramento e comprovacao da agenda

O painel separa tres estados:

- **Sistema**: estado interno atual do ESP32;
- **Estado Esperado**: resultado calculado pela agenda para o horario atual;
- **Verificacao Agenda**: informa se o estado interno do ESP32 corresponde ao esperado pela agenda.

A fonte ativa tambem mostra o dia e o intervalo selecionados. Os eventos de armar, desarmar e divergencia registram fonte, dia, numero do intervalo e janela de horario.

### Historico de eventos

Os 40 eventos mais recentes continuam disponiveis em `/api/events`. Alem disso, os eventos sao gravados no SPIFFS em formato NDJSON:

- `/api/events/history`: arquivo persistente atual;
- `/api/events/archive`: arquivo anterior, criado quando o atual atinge aproximadamente 32 KB.

O historico sobrevive a reinicios e ao envio somente do firmware. O envio do SPIFFS com `uploadfs` recria o sistema de arquivos e apaga esse historico.

### Heartbeat e alerta externo

O endpoint `/api/health` fornece hora, NTP, fonte, intervalo, estado esperado e estado interno. Ele responde:

- HTTP `200` quando o relogio e os estados estao coerentes;
- HTTP `503` quando existe divergencia ou a data NTP ainda nao e valida.

Para monitorar mesmo com o navegador fechado, execute a tarefa **Monitor: Agenda ESP32** no VS Code. O monitor consulta o ESP32 a cada 30 segundos, emite alerta sonoro/mensagem do Windows quando fica offline ou divergente e grava as mudancas em `.tools/monitor-agenda.log`.

No painel web, os indicadores **Verificacao Agenda** e **Conexao ESP32** funcionam como botoes de diagnostico. Clique em qualquer um deles para abrir `/diag`, onde sao exibidos estado esperado, estado interno, rede, memoria, causa do ultimo reset e eventos recentes.

O endereco padrao do monitor e `http://192.168.68.120`. Se o IP mudar, execute `.tools/monitor-agenda.ps1` informando `-DeviceUrl`, ou reserve esse IP no roteador.

### Retorno fisico da central no GPIO34

O retorno fisico da central pelo GPIO34 **nao esta habilitado no firmware atual**. O GPIO34 nao e configurado, nao e lido e nao participa da verificacao da agenda. O painel web tambem nao possui opcao para habilitar esse recurso.

O autoteste com GPIO15 e o endpoint `/api/opto-test` tambem nao estao implementados nesta versao. Portanto, nao conecte o modulo esperando monitoramento ou autoteste pelo firmware atual.

Para uma futura implementacao, devem ser respeitados estes requisitos eletricos:

- usar contato seco ou optoacoplador entre a central e o ESP32;
- limitar o sinal do GPIO34 a `0–3,3 V`;
- garantir que a interface forneca um nivel definido em `3,3 V`, pois o GPIO34 nao possui pull-up interno; use pull-up externo somente quando a saida do modulo nao possuir essa polarizacao;
- nunca conectar diretamente uma saida de `12 V`, sirene ou PGM da central ao ESP32;
- compartilhar GND apenas se o circuito de interface escolhido exigir; com optoacoplador, prefira isolamento galvanico.

### Recuperacao depois de reinicio

Dentro de uma janela ativa:

- o ESP32 nao envia pulso no meio da janela depois de reiniciar, pois um pulso cego poderia alternar uma central que ja estivesse armada;
- como nao existe retorno fisico habilitado, o firmware nao confirma o estado real da central depois do reinicio.

Essa protecao torna a recuperacao automatica segura para centrais acionadas por pulso.

## Como configurar no painel web

1. Abra o endereco IP do ESP32 no navegador ou pelo aplicativo Android.
2. Em **Configuracao Base (Fallback)**, escolha se a base deve ficar habilitada e informe os horarios.
3. Marque **Priorizar configuracao base** somente quando quiser suspender temporariamente a execucao das regras semanal e mensal.
4. Clique em **Salvar Configuracoes**.
5. Abra os agendamentos semanal e mensal e habilite ate tres intervalos nos dias desejados.
6. Clique em **Salvar Agendamento Semana e Mes**.
7. Confira no topo do painel a fonte ativa e os horarios efetivos.

Os botoes de preenchimento rapido configuram o primeiro intervalo dos dias escolhidos. Os intervalos 2 e 3 devem ser configurados diretamente nas tabelas. Ao limpar regras, todos os tres intervalos dos dias correspondentes sao desabilitados.

A fonte exibida pode ser:

- `fallback`: configuracao base;
- `weekly`: regra semanal;
- `monthly`: regra mensal;
- `none`: nenhuma regra aplicavel e fallback desabilitado.

Se **Verificacao Agenda** indicar `DIVERGENCIA`, consulte `/diag`, confira `/api/events` e verifique alimentacao, NTP e conexao com a central.

## Persistencia e envio para o ESP32

As configuracoes e agendas sao armazenadas em `/config.json` no SPIFFS. Elas sobrevivem a reinicios e ao envio apenas do firmware.

Ao carregar um `/config.json` do formato anterior, o firmware preserva cada regra existente como o primeiro intervalo do respectivo dia. Os outros dois intervalos iniciam desabilitados e o novo formato e gravado no proximo salvamento.

O envio do sistema de arquivos com `uploadfs` recria a imagem do SPIFFS e pode apagar configuracoes, agendas e credenciais salvas anteriormente. Depois de executar **PIO: Upload Completo (FS + FW)**, confira novamente os horarios e regras no painel.

Para enviar todas as alteracoes do projeto:

1. execute **PIO: Upload FS (SPIFFS)** para atualizar a interface web;
2. execute **PIO: Upload Firmware** para atualizar o programa;
3. ou execute **PIO: Upload Completo (FS + FW)** para realizar as duas etapas em sequencia.

Um envio bem-sucedido apresenta `[SUCCESS]` e `Hash of data verified` em ambas as etapas.

## Resumo rapido

- Base prioritaria habilitada: somente a base funciona.
- Base habilitada sem prioridade: mensal vence semanal; semanal vence base.
- Base desabilitada: ela nunca entra automaticamente e a fonte pode ser `none`.
- Cada dia semanal ou mensal aceita ate tres intervalos ativos.
- Um intervalo mensal habilitado seleciona a fonte mensal para o dia inteiro.
- Intervalos sobrepostos mantem o sistema armado enquanto pelo menos uma janela estiver ativa.
- O painel compara o estado esperado pela agenda com o estado interno do ESP32.
- `/api/health` permite monitoramento externo e alerta de indisponibilidade.
- Eventos ficam persistidos no SPIFFS e identificam a regra executada.
- O GPIO34 e o autoteste pelo GPIO15 nao estao habilitados nesta versao.
- Regras em dias diferentes nao entram em conflito.
- Nenhuma regra e apagada ao alternar a prioridade da base.
- A regra pode mudar na virada da meia-noite.
