# QO100 Bridge para SDR++

Módulo independente para macOS que integra a ponte PlutoSky TX2 ao SDR++. O WSJT-X ou JTDX continua responsável pelo FT8 e pelo PTT. O módulo inclui seu próprio servidor CAT compatível com os comandos Hamlib usados neste projeto. Não exige rigctld, o módulo rigctl_server do SDR++ ou o aplicativo QO-100 Bridge separado.

## Roteamento

    SDR++ rádio RX → QO100 RX Left → VB-Cable canal 1 → WSJT-X/JTDX entrada Left
    WSJT-X/JTDX saída Right → VB-Cable canal 2 → módulo → PlutoSky TX2
    WSJT-X/JTDX CAT/PTT → 127.0.0.1:4535 → módulo

O módulo escreve somente no canal esquerdo para RX e lê somente o direito para TX. O cabo virtual estéreo precisa preservar os canais. No Mac de desenvolvimento, o VB-Cable apresentou aproximadamente 67 dB de separação no teste de loopback a 44,1 kHz. O módulo usa 48 kHz, ainda a validar na estação.

## Compilar no macOS

Requer Xcode Command Line Tools, CMake, Python 3 e uma instalação do SDR++ com libsdrpp_core.dylib e libportaudio.2.dylib no pacote. O alvo inicial é Apple Silicon. Os cabeçalhos do SDR++ e VOLK são obtidos em revisões fixas pelo script de preparação. Uma versão diferente do SDR++ pode ter ABI incompatível.

    ./scripts/prepare-sdk.sh
    ./scripts/build-macos.sh
    ./scripts/test-cat.sh

O padrão do script de compilação é /Applications/ Radio/SDR++.app. Para outro caminho:

    SDRPP_APP="/Applications/SDR++.app" ./scripts/build-macos.sh

O resultado fica em dist/Plugins. O teste CAT usa um servidor simulado sem acesso ao PlutoSky. Se rigctl estiver disponível no PATH, também testa a negociação com Hamlib.

## Instalar em uma cópia do SDR++

Feche o SDR++ antes de usar a cópia. O script cria um novo pacote e não altera o aplicativo original.

    ./scripts/install-copy.sh

O destino padrão é ~/Applications/SDR++ QO100.app. Para outro SDR++, use a mesma variável SDRPP_APP na compilação e instalação. O script não substitui um destino existente. A cópia é assinada localmente com assinatura ad hoc e recebe a descrição de acesso ao microfone exigida pelo macOS. O sistema pode solicitar autorização de áudio novamente após uma recompilação.

## Configurar

1. Abra a cópia do SDR++. Autorize o acesso ao áudio virtual se o macOS solicitar.
2. No Module Manager, adicione uma instância de qo100_bridge se ainda não existir.
3. No painel QO-100, selecione VB-Cable, confira o IP do PlutoSky e a porta CAT 4535. O CAT inicia com o módulo. A porta pode ser alterada com o servidor parado.
4. Na saída de áudio do VFO do rádio, selecione o sink QO100 RX Left.
5. No WSJT-X/JTDX, selecione Hamlib NET rigctl em 127.0.0.1:4535, PTT CAT, USB e split desligado. Configure entrada e saída como VB-Cable, com entrada Left e saída Right. Confirme que a versão do aplicativo oferece essa seleção de canais.
6. Confira a recepção antes de armar o TX2 no painel. O módulo carrega com TX desarmado. O botão de armação exige confirmação explícita. O PTT é comandado pelo cliente CAT.

O endereço padrão é 192.168.2.227. O intervalo CAT aceito é 2400,040 a 2400,077 MHz. A frequência RF em USB inclui a frequência de áudio do sinal. O módulo aguarda áudio no canal direito, limita cada período de TX a 20 segundos e desliga em caso de perda de áudio, mudança de frequência ou falha de IIO. Após uma falha durante o PTT, solte o PTT antes de tentar novamente.

O servidor escuta apenas no loopback. Implementa um subconjunto de comandos rigctl para frequência, modo USB, PTT e consultas de estado, incluindo respostas estendidas comuns. Clientes simultâneos podem consultar o estado. Apenas o cliente que acionou o PTT pode controlá-lo até liberar ou desconectar. Use um único controlador de frequência/PTT por vez.

Os eventos ficam em qo100_bridge.log na pasta de configuração do SDR++. O arquivo é limpo após 7 dias de idade ou ao atingir 100 MB, na próxima manutenção durante o uso.

## Estado da validação

Compilação, carregamento dinâmico dos símbolos, empacotamento em cópia temporária e testes CAT simulados foram verificados no Mac de desenvolvimento. A integração interativa no SDR++, o roteamento completo WSJT-X/JTDX a 48 kHz e a transmissão RF pelo PlutoSky ainda precisam de validação na estação. O projeto não mede potência RF nem SWR.

## Componentes e licenças

O módulo usa a API de módulos do SDR++ (https://github.com/AlexandreRouma/SDRPlusPlus), com referência ao módulo rigctl_server para o ciclo de vida. O servidor CAT é implementado neste projeto. O motor I/Q deriva da ponte QO-100 para macOS. Os cabeçalhos e bibliotecas de libiio 0.17 e libusb são distribuídos sob suas licenças LGPL. Os textos estão em licenses/. Consulte também https://github.com/analogdevicesinc/libiio/tree/v0.17 e https://github.com/libusb/libusb. A integração com SDR++ está sujeita à GPLv3.
