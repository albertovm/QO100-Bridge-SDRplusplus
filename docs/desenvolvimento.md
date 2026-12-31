# Desenvolvimento no macOS

## Organização

| Caminho | Responsabilidade |
| --- | --- |
| `src/module.cpp` | Painel, ciclo de vida, seleção do sink Radio e áudio VB-Cable |
| `src/cat.cpp` | Servidor TCP com subconjunto de comandos Hamlib |
| `src/engine.cpp` | Controle IIO, PTT, buffers e níveis de áudio |
| `include/tx_dsp.h` | Conversão de áudio para I/Q e reamostragem |
| `pluto-source/main.cpp` | Source Pluto adaptado, descoberta e publicação do IP selecionado |
| `scripts/` | Preparação do SDK, compilação, instalação e teste CAT |
| `tests/` | Testes do servidor CAT sem acesso ao rádio |

O Bridge consulta o módulo Pluto já carregado para obter o endereço selecionado. O controle de PTT usa uma conexão IIO separada da conexão de amostras. O monitor verifica o estado periodicamente e protege o ciclo de vida do buffer com um mutex.

## Compilação e testes

```sh
./scripts/prepare-sdk.sh
./scripts/build-macos.sh
./scripts/test-cat.sh
```

O resultado fica em `dist/Plugins`. O script de compilação ajusta os caminhos das bibliotecas para o pacote SDR++ e assina os módulos localmente. A compatibilidade depende da ABI do SDR++ instalado. Use `SDRPP_APP` para apontar para outro pacote compatível.

O teste CAT inicia um servidor simulado em uma porta local livre. Quando `rigctl` está disponível, o teste também verifica a negociação Hamlib. Nenhum desses testes aciona o Pluto.

## Instalação e identidade do aplicativo

O instalador copia o SDR++ e os módulos, configura um perfil independente e assina o pacote. O script `use-native-bundle.py` adapta a string de diretório padrão no core da cópia e seleciona `sdrpp` como executável principal. O link `qo100` aponta para `sdrpp-qo100` na pasta Application Support.

A cópia usa assinatura ad hoc. Uma recompilação pode exigir nova autorização do macOS. O instalador interrompe se a string esperada no core não existir.

## Validação de alterações

- Execute os testes CAT após alterar comandos ou estados.
- Confira PTT OFF, mudança de frequência, perda de conexão e limite de tempo ao alterar o motor.
- Valide a separação L/R a 48 kHz na estação.
- Verifique potência, espectro e tempo de queda de RF com instrumentação apropriada antes de operar a cadeia.

Consulte o [guia de operação](operacao-macos.md) para configuração e diagnóstico.
