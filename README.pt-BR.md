# QO100 Bridge para SDR++ no macOS

[English](README.md)

O módulo `qo100_bridge.dylib` integra o áudio RX/TX do WSJT-X ao Pluto e oferece CAT. O SDR++ e o PlutoSDR Source permanecem originais. A compilação foi feita para Apple Silicon e exige uma ABI compatível com o SDR++ instalado.

## Funcionamento

- O módulo registra o sink QO100 RX Left e o seleciona para o stream Radio.
- O RX é enviado ao canal esquerdo do VB-Cable. A ponte regula o nível automaticamente, antes do volume do SDR++, para um alvo de pico de −20 dBFS, com limite de −6 dBFS.
- O TX usa o canal direito do VB-Cable e recebe frequência e PTT pelo CAT.
- O endereço do Pluto é lido da descrição do dispositivo salva pelo PlutoSDR Source original no perfil ativo do SDR++. O source precisa estar selecionado e a descrição deve conter um IPv4.
- A escuta opcional usa uma saída separada e acompanha o volume de Radio no SDR++.
- A ponte não altera o código do SDR++, do Source ou de outros módulos.

O Source original continua dependendo de sua própria descoberta de dispositivos. Se ele não detectar o Pluto ou não salvar um IPv4 na descrição, a ponte não consegue determinar com segurança o endereço selecionado e mantém o TX desarmado.

## Baixar o módulo pronto

1. Abra a [página de releases](https://github.com/albertovm/QO100-Bridge-SDRplusplus/releases/latest).
2. Em **Assets**, baixe [qo100_bridge.dylib](https://github.com/albertovm/QO100-Bridge-SDRplusplus/releases/latest/download/qo100_bridge.dylib). O arquivo é para macOS Apple Silicon.
3. Confira a integridade com `shasum -a 256 qo100_bridge.dylib` na pasta do download e compare o resultado com `qo100_bridge.dylib.sha256` da release.

## Passo 1 — Pré-instalação do VB-CABLE no macOS

**Antes de instalar ou usar o QO100 Bridge, instale o VB-CABLE para macOS.** Ele conecta o áudio do SDR++ ao WSJT-X/JTDX.

1. Acesse a [página oficial do VB-CABLE](https://vb-audio.com/Cable/).
2. Baixe o pacote **VBCable_MACDriver** para macOS, compatível com Intel e Apple Silicon.
3. Abra o ZIP e o DMG e execute o instalador seguindo as instruções do fabricante.
4. Depois de instalar, confira se o dispositivo VB-Cable aparece em **Configuração de Áudio e MIDI** no macOS. Configure entrada e saída em 48 kHz.

## Passo 2 — Instalar o módulo no SDR++ original

Feche o SDR++. Os passos abaixo mantêm o aplicativo e os outros módulos intactos. Usam o perfil padrão do macOS. Se você usa um perfil personalizado, substitua a pasta `sdrpp` pelo caminho desse perfil.

1. No Terminal, copie o módulo baixado para a pasta do perfil.

   ```sh
   mkdir -p "$HOME/Library/Application Support/sdrpp/modules"
   cp "$HOME/Downloads/qo100_bridge.dylib" "$HOME/Library/Application Support/sdrpp/modules/"
   ```

2. Faça backup da configuração e abra o arquivo para edição.

   ```sh
   cp "$HOME/Library/Application Support/sdrpp/config.json" "$HOME/Library/Application Support/sdrpp/config.json.bak"
   nano "$HOME/Library/Application Support/sdrpp/config.json"
   ```

3. Na lista JSON `modules`, adicione o caminho absoluto do arquivo. Preserve os itens existentes. Para ver o caminho correto, execute `echo "$HOME/Library/Application Support/sdrpp/modules/qo100_bridge.dylib"` em outro Terminal. Exemplo

   ```json
   "modules": [
       "/Users/SEU_USUARIO/Library/Application Support/sdrpp/modules/qo100_bridge.dylib"
   ]
   ```

   Se a lista já tiver itens, separe-os por vírgulas. Não use `~` ou `$HOME` dentro do JSON. No nano, salve com Ctrl+O, Enter e saia com Ctrl+X.

4. Abra o SDR++. Em **Module Manager**, crie uma instância do tipo `qo100_bridge` com o nome `QO100 Bridge`.
5. Selecione o PlutoSDR Source original e o cabo estéreo no painel da ponte.

A release foi compilada para Apple Silicon. A versão do SDR++ precisa ter ABI e bibliotecas compatíveis com o SDK usado. Se o módulo não aparecer, confira o log do SDR++ para erros de carregamento. O perfil padrão fica em `~/Library/Application Support/sdrpp`.

## Passo 3 — Configurar WSJT-X/JTDX

Em **Radio**, selecione Hamlib NET rigctl, servidor `127.0.0.1:4533`, PTT CAT, modo USB e Split None. Em **Audio**, selecione VB-Cable com entrada Left e saída Right, a 48 kHz. Verifique o Test CAT com a transmissão desativada.

O [guia de operação](docs/operacao-macos.md#passo-3--configurar-wsjt-x-ou-jtdx) detalha a configuração e a verificação dos canais.

## Compilar

Requer Xcode Command Line Tools, CMake, Python 3 e um pacote SDR++ compatível com as bibliotecas PortAudio e IIO. O SDK usado na compilação está fixado em scripts/prepare-sdk.sh.

```sh
./scripts/prepare-sdk.sh
./scripts/build-macos.sh
./scripts/test-cat.sh
./scripts/test-audio-ring.sh
```

O resultado é `dist/Plugins/qo100_bridge.dylib`. O script não gera nem instala um Pluto Source alternativo. Para copiar a ponte a um diretório existente, use `./scripts/install-module.sh /caminho/do/diretorio/de/modulos`. O script recusa sobrescrever um módulo existente; faça backup antes de atualizar.

Consulte também a [arquitetura](docs/desenvolvimento.md).

Para operação FT8, Full Duplex, diagnóstico de chamadas e medição de RF, consulte a seção [FT8 no QO-100](docs/operacao-macos.md#ft8-no-qo-100) do guia de operação.

## Segurança e limitações

Use um único controlador CAT/PTT por vez. Mantenha o CAT em loopback, pois ele não tem autenticação. Confira o conector TX físico, use carga adequada e ganho baixo nos testes iniciais e confirme a RF com instrumentação apropriada. A autorização e os limites de operação são responsabilidade do operador.
