# QO100 Bridge para SDR++ no macOS

O módulo `qo100_bridge.dylib` integra o áudio RX/TX do WSJT-X ao Pluto e oferece CAT. O SDR++ e o PlutoSDR Source permanecem originais. A compilação foi feita para Apple Silicon e exige uma ABI compatível com o SDR++ instalado.

## Funcionamento

- O módulo registra o sink QO100 RX Left e o seleciona para o stream Radio.
- O RX é enviado ao canal esquerdo do VB-Cable. A ponte regula o nível automaticamente, antes do volume do SDR++, para um alvo de pico de −20 dBFS, com limite de −6 dBFS.
- O TX usa o canal direito do VB-Cable e recebe frequência e PTT pelo CAT.
- O endereço do Pluto é lido da descrição do dispositivo salva pelo PlutoSDR Source original no perfil ativo do SDR++. O source precisa estar selecionado e a descrição deve conter um IPv4.
- A ponte não altera o volume nem o código do SDR++, do Source ou de outros módulos.

O Source original continua dependendo de sua própria descoberta de dispositivos. Se ele não detectar o Pluto ou não salvar um IPv4 na descrição, a ponte não consegue determinar com segurança o endereço selecionado e mantém o TX desarmado.

## Compilar e instalar

Requer Xcode Command Line Tools, CMake, Python 3 e um pacote SDR++ compatível com as bibliotecas PortAudio e IIO. O SDK usado na compilação está fixado em scripts/prepare-sdk.sh.

```sh
./scripts/prepare-sdk.sh
./scripts/build-macos.sh
./scripts/test-cat.sh
```

O resultado é `dist/Plugins/qo100_bridge.dylib`. O script não gera nem instala um Pluto Source alternativo.

Feche o SDR++ antes de instalar. Copie o arquivo para o diretório de módulos configurado no SDR++ ou execute

```sh
./scripts/install-module.sh /caminho/do/diretorio/de/modulos
```

O instalador só copia a ponte e não substitui um arquivo existente. No SDR++, crie uma instância de `qo100_bridge` no gerenciador de módulos. Use o PlutoSDR Source já instalado. Se o pacote exigir assinatura para carregar extensões, siga o procedimento do distribuidor do SDR++; o instalador não reassina o aplicativo.

Consulte o [guia de operação](docs/operacao-macos.md) e a [arquitetura](docs/desenvolvimento.md).
