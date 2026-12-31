# QO100 Bridge para SDR++ no macOS

Módulo independente para macOS que integra o PlutoSky ao SDR++. O WSJT-X/JTDX controla frequência e PTT pelo servidor CAT do módulo. A cópia usa um perfil separado e mantém o SDR++ original intacto. A compilação foi realizada em Apple Silicon. Linux e Windows ficam fora do escopo.

## Documentação

- [Guia de operação e diagnóstico](docs/operacao-macos.md)
- [Arquitetura e desenvolvimento](docs/desenvolvimento.md)

## Roteamento

    SDR++ Radio RX → QO100 RX Left → VB-Cable Left → WSJT-X/JTDX entrada Left
    WSJT-X/JTDX saída Right → VB-Cable Right → QO100 Bridge → PlutoSky TX1 ou TX2
    WSJT-X/JTDX CAT/PTT → 127.0.0.1:4533 → QO100 Bridge

O sink envia o áudio RX somente ao canal esquerdo. O transmissor lê somente o canal direito. Use um cabo virtual estéreo a 48 kHz com canais independentes. O painel mostra os picos de entrada L/R em dBFS. Confirme também os canais selecionados no WSJT-X.

## Compilar

Requer Xcode Command Line Tools, CMake, Python 3 e um pacote SDR++ com as bibliotecas libsdrpp_core, PortAudio, IIO, ad9361 e VOLK usadas pelo script. O SDK do SDR++ e os cabeçalhos VOLK são obtidos em revisões fixas. A ABI do pacote instalado precisa corresponder ao SDK.

    ./scripts/prepare-sdk.sh
    ./scripts/build-macos.sh
    ./scripts/test-cat.sh

O caminho padrão é /Applications/ Radio/SDR++.app. Para outro pacote compatível, defina SDRPP_APP na compilação e instalação. Os módulos ficam em dist/Plugins. O teste CAT usa um servidor simulado sem acesso ao rádio. Se rigctl estiver no PATH, testa também a negociação Hamlib.

## Instalar uma cópia

Abra o SDR++ original ao menos uma vez para criar seu perfil. Depois execute

    ./scripts/install-copy.sh

O destino padrão é ~/Applications/SDR++ QO100.app. O script não substitui um destino existente. SDRPP_SEED pode indicar outra pasta de configuração inicial. O perfil QO100 fica em ~/Library/Application Support/sdrpp-qo100. Um link chamado qo100 aponta para esse perfil, pois a cópia usa o executável nativo do SDR++ como principal. O script adapta a string de caminho padrão no core da cópia e assina o pacote localmente. Ele falha se a string esperada não existir. O macOS pode solicitar acesso ao microfone e à rede local.

## Configurar e operar

1. Abra SDR++ QO100 e selecione PlutoSDR em Source. A ponte acompanha o Pluto selecionado, sem campo de IP separado.
2. QO100 Bridge registra QO100 RX Left e o seleciona automaticamente para o stream Radio quando o módulo inicia.
3. No painel da ponte, confira VB-Cable, Freq. TX, Gain Pluto e TX output. Para mudar cabo, saída ou endereço/porta CAT, pare o servidor CAT. Start o reinicia. O padrão é 127.0.0.1:4533.
4. No WSJT-X/JTDX, use Hamlib NET rigctl em 127.0.0.1:4533, PTT CAT, USB e split desligado. Configure entrada e saída VB-Cable, com entrada Left e saída Right quando disponíveis.
5. Gain Pluto varia de -89,75 a 0 dB em passos de 0,25 dB. O padrão é -30 dB. Zero corresponde ao ganho máximo do dispositivo, sem indicar potência em watts. Meça a potência com carga e instrumentação adequadas.
6. O TX arma automaticamente quando a ponte e o CAT estão ativos e o Pluto está selecionado. O PTT e o áudio no canal direito iniciam a transmissão. Stop do CAT desarma a ponte.

O intervalo CAT aceito é 2400,040 a 2400,077 MHz. O módulo limita cada transmissão a 20 segundos e interrompe em caso de silêncio prolongado, mudança de frequência ou falha IIO. Isso atende ciclos FT8; WSPR exige outra política de duração. O monitor PTT usa uma conexão IIO separada para solicitar powerdown e cancelar o buffer. O log registra a causa e o tempo de confirmação da escrita IIO. A confirmação não mede a queda da RF.

O painel mostra Last TX event abaixo de RX sink. O arquivo qo100_bridge.log fica no perfil QO100 e registra eventos com horário. A manutenção remove o arquivo após 7 dias ou ao atingir 100 MB. O CAT não tem autenticação. Mantenha o servidor em loopback salvo quando houver necessidade de uma rede confiável. Use um único controlador de PTT por vez.

## Validação

A compilação macOS, o CAT com Hamlib e ciclos de TX na estação foram observados. O monitor PTT foi testado com IIO simulado e confirmações IIO foram observadas na estação. A medição do tempo de queda de RF, potência, espectro e chegada ao satélite requer instrumentação externa. A seleção TX1/TX2 deve ser validada na instalação.

## Licenças

A integração usa a API do SDR++ (https://github.com/AlexandreRouma/SDRPlusPlus). O módulo PlutoSDR Source adaptado deriva do código desse projeto, sob GPLv3. O servidor CAT e o motor I/Q fazem parte deste repositório. Os textos de licença estão em licenses/. A versão atual vincula IIO, PortAudio, ad9361 e VOLK do pacote SDR++.
