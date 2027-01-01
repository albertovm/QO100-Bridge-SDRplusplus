# Arquitetura no macOS

[English](architecture.md)

| Caminho | Responsabilidade |
| --- | --- |
| src/module.cpp | Painel, sink, ganho RX e leitura do IP salvo pelo Source original |
| src/cat.cpp | Servidor CAT |
| src/engine.cpp | Controle IIO, áudio TX e PTT |
| include/tx_dsp.h | Conversão de áudio para I/Q |
| scripts/ | Compilação, instalação da ponte e testes |

A ponte usa a API de streams do SDR++ para receber o áudio antes do volume. Para o IP, lê o campo device de plutosdr_source_config.json no perfil ativo e verifica source no config.json. A API pública examinada não expõe o endereço selecionado. A leitura depende do formato de configuração do Source original e não confirma, por si só, que o dispositivo está aberto.

Apenas qo100_bridge.dylib é compilado e distribuído para instalação. Os arquivos históricos do Source adaptado e do instalador de cópia não fazem parte da compilação atual.

Execute ./scripts/test-cat.sh para testar o CAT simulado. Valide o roteamento L/R, nível de áudio e seleção do dispositivo na instalação. A validação de RF requer instrumentação externa.
