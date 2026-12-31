# Guia de operação no macOS

Este guia cobre a cópia SDR++ QO100, o módulo QO100 Bridge e o WSJT-X/JTDX. A compilação foi validada em Apple Silicon. A potência e o espectro RF precisam de instrumentação externa.

## Caminho do sinal

```text
Recepção
PlutoSDR → SDR++ Radio → QO100 RX Left → VB-Cable L → WSJT-X entrada Left

Transmissão
WSJT-X saída Right → VB-Cable R → QO100 Bridge → PlutoSky TX1 ou TX2

Controle
WSJT-X → Hamlib NET rigctl → 127.0.0.1:4533 → frequência e PTT
```

O sink converte o áudio do Radio para mono e o envia ao canal esquerdo do cabo. O transmissor lê apenas o canal direito. Os dois aplicativos precisam usar o mesmo cabo estéreo a 48 kHz. A seleção de canais depende das opções disponíveis na versão do WSJT-X/JTDX.

## Instalação

1. Instale o SDR++ compatível e um cabo virtual estéreo, como VB-Cable.
2. Abra o SDR++ original uma vez para criar o perfil inicial.
3. Na pasta do projeto, execute os comandos abaixo.

```sh
./scripts/prepare-sdk.sh
./scripts/build-macos.sh
./scripts/test-cat.sh
./scripts/install-copy.sh
```

O instalador cria `~/Applications/SDR++ QO100.app` e um perfil separado em `~/Library/Application Support/sdrpp-qo100`. Ele interrompe a instalação se o destino já existir. Para uma atualização, preserve o perfil e faça backup da cópia existente antes de instalar em um novo destino. O instalador aceita um caminho de destino como argumento.

O macOS pode solicitar acesso ao microfone e à rede local. Confira as permissões de SDR++ QO100 em Ajustes do Sistema → Privacidade e Segurança. O acesso ao microfone também é usado para ler a entrada do cabo virtual.

## Configuração do SDR++

1. Abra SDR++ QO100 e selecione PlutoSDR em Source. Escolha o Pluto detectado e inicie a recepção pelo botão de reprodução do SDR++.
2. Abra QO100 Bridge. Pluto Source mostra o endereço selecionado no Source. A ponte acompanha essa seleção.
3. O módulo registra QO100 RX Left e o seleciona para o stream Radio ao iniciar. Confira a seleção em Sinks e o estado de RX sink.
4. Confira o cabo em RX left / TX right. Para alterar o cabo ou a saída TX, pare o CAT, faça a seleção e pressione Start.
5. Confira Freq. TX e Gain Pluto. A frequência é atualizada pelo CAT. O ganho é aplicado na próxima transmissão.

A frequência de recepção do SDR++ é independente da frequência TX recebida pelo CAT. Ajuste o RX conforme a frequência intermediária e o conversor da estação.

## Configuração do WSJT-X

| Campo | Valor |
| --- | --- |
| Rig | Hamlib NET rigctl |
| Network Server | 127.0.0.1:4533 |
| PTT Method | CAT |
| Mode | USB |
| Split | None |
| Audio Input | VB-Cable, Left |
| Audio Output | VB-Cable, Right |

Se a porta CAT tiver sido alterada no módulo, use a mesma porta no WSJT-X. Test CAT verifica a conexão. Mantenha Test PTT e a transmissão desativados durante a configuração inicial.

Se a versão do aplicativo não oferecer Left e Right, valide o mapeamento real do dispositivo de áudio antes de transmitir. O indicador Cable input L/R mostra os picos recebidos pelo módulo em dBFS.

## Painel e estados

| Indicador | Significado |
| --- | --- |
| Pluto Source | Endereço do Pluto selecionado no Source |
| CAT | Endereço, porta e estado do servidor |
| Client | Presença de cliente CAT conectado |
| Freq. TX | Frequência de dial recebida pelo CAT, exibida em MHz |
| TX output | Saída física selecionada, TX1 ou TX2 |
| Gain Pluto | Ganho de hardware aplicado à saída selecionada |
| Cable input L/R | Picos dos dois canais de entrada do cabo virtual |
| RX sink | Estado da saída de áudio do Radio |
| Last TX event | Horário e causa do último evento de parada ou erro |

O ganho vai de −89,75 a 0 dB em passos de 0,25 dB. O padrão é −30 dB. Zero é o ganho máximo informado pelo dispositivo, sem equivalência direta em watts. O controle Pwr do WSJT-X altera o áudio, mas a normalização do DSP pode reduzir seu efeito sobre a amplitude RF. Use Gain Pluto para ajustar o ganho de hardware.

## PTT e transmissão

Com o módulo, CAT e Pluto disponíveis, a ponte se arma automaticamente. O TX começa quando recebe PTT pelo CAT e detecta áudio suficiente no canal direito. O PTT OFF encerra a transmissão. Stop no CAT desarma a ponte.

O monitor independente solicita powerdown por uma conexão IIO separada e cancela o buffer quando detecta uma condição de parada. O limite de transmissão é de 20 segundos. A ponte também interrompe em caso de silêncio prolongado, mudança de frequência ou falha IIO. O intervalo CAT aceito é de 2400,040 a 2400,077 MHz.

A confirmação IIO indica que a escrita de powerdown foi aceita. A queda efetiva da RF precisa ser verificada com instrumentação. Antes de conectar a cadeia de transmissão, valide com carga adequada, potência reduzida e medidor de potência. A autorização e os limites aplicáveis à operação continuam sob responsabilidade do operador.

## Diagnóstico

O arquivo `~/Library/Application Support/sdrpp-qo100/qo100_bridge.log` contém os eventos com horário. Para acompanhar as últimas linhas sem modificar o arquivo

```sh
tail -f "$HOME/Library/Application Support/sdrpp-qo100/qo100_bridge.log"
```

| Sintoma | Verificações |
| --- | --- |
| PlutoSky connection failed | Confira o Source, a rede local do macOS e a conectividade com o IP selecionado. O log registra o erro IIO quando disponível. |
| Client: none | Confira Hamlib NET rigctl, endereço e porta no WSJT-X. Verifique se o CAT está listening. |
| RX sink com erro de áudio | Confira o cabo selecionado, sua configuração estéreo a 48 kHz e a permissão de áudio do macOS. |
| TX armado sem transmitir | Confira PTT CAT, a saída de áudio do WSJT-X e o nível do canal R. |
| PTT OFF | O cliente liberou o PTT. Confira a sequência no WSJT-X. |
| TX audio silence | O canal direito ficou abaixo do limiar por tempo prolongado. Confira o roteamento e o nível de saída. |
| TX time limit | O limite de 20 segundos foi atingido. A ponte atual não atende ciclos longos de WSPR. |
| TX frequency changed | A frequência mudou durante o TX. Solte o PTT antes de repetir. |
| TX powerdown unconfirmed | A confirmação IIO falhou. Interrompa a cadeia RF por meio independente e verifique o equipamento antes de retomar. |

O CAT não tem autenticação. Mantenha o servidor em loopback quando WSJT-X e SDR++ estiverem no mesmo Mac. Use apenas um controlador de PTT por vez.
