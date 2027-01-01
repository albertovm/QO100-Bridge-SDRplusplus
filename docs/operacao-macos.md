# Guia de operação no macOS

[English](macos-operations.md)

Este guia cobre o SDR++ original, o módulo QO100 Bridge e o WSJT-X/JTDX. A compilação foi validada em Apple Silicon. A potência e o espectro RF precisam de instrumentação externa.

## Caminho do sinal

```text
Recepção
PlutoSDR → SDR++ Radio → QO100 RX Left → VB-Cable L → WSJT-X entrada Left

Transmissão
WSJT-X saída Right → VB-Cable R → QO100 Bridge → PlutoSky TX1 ou TX2

Controle
WSJT-X → Hamlib NET rigctl → 127.0.0.1:4533 → frequência e PTT
```

O ganho RX é sempre automático na ponte e independe do volume do SDR++. O alvo é −20 dBFS de pico, com limite de −6 dBFS. O sink converte o áudio do Radio para mono e o envia ao canal esquerdo do cabo. O transmissor lê apenas o canal direito. Os dois aplicativos precisam usar o mesmo cabo estéreo a 48 kHz. A seleção de canais depende das opções disponíveis na versão do WSJT-X/JTDX.

## Passo 1 — Pré-instalação do VB-CABLE

**Instale o VB-CABLE para macOS antes do módulo QO100 Bridge.** Baixe o pacote `VBCable_MACDriver` na [página oficial do VB-Audio](https://vb-audio.com/Cable/). Abra o ZIP e o DMG e siga o instalador do fabricante. Confira o dispositivo em Configuração de Áudio e MIDI e configure entrada e saída em 48 kHz.

## Passo 2 — Instalação do módulo

Baixe `qo100_bridge.dylib` em **Assets** na [última release](https://github.com/albertovm/QO100-Bridge-SDRplusplus/releases/latest). Siga os [passos pelo Finder e Module Manager](../README.pt-BR.md#passo-2--instalar-a-ponte-pelo-finder) para instalar e habilitar o módulo. A versão distribuída é para Apple Silicon e exige ABI compatível.

O macOS pode solicitar acesso ao microfone e à rede local. O acesso ao microfone é usado para ler a entrada do cabo virtual.

## Configuração do SDR++

1. Abra o SDR++ original e selecione PlutoSDR em Source. Escolha o Pluto detectado e inicie a recepção pelo botão de reprodução do SDR++.
2. Abra QO100 Bridge. Pluto Source mostra o IPv4 extraído da descrição salva pelo Source original no perfil ativo. Se a descrição não contiver IPv4, o TX permanece desarmado.
3. O módulo registra QO100 RX Left e o seleciona para o stream Radio ao iniciar. Confira a seleção em Sinks e o estado de RX sink.
4. Confira o cabo em RX left / TX right. Para alterar o cabo ou a saída TX, pare o CAT, faça a seleção e pressione Start.
5. Confira Freq. TX e Gain Pluto. A frequência é atualizada pelo CAT. O ganho é aplicado na próxima transmissão.

A frequência de recepção do SDR++ é independente da frequência TX recebida pelo CAT. Ajuste o RX conforme a frequência intermediária e o conversor da estação.

## Passo 3 — Configurar WSJT-X ou JTDX

Faça esta etapa depois de instalar o VB-CABLE e criar a instância QO100 Bridge no SDR++. Os nomes dos menus podem variar entre versões do WSJT-X e JTDX.

1. Abra o SDR++ e selecione o PlutoSDR original. Inicie o RX e confira se o painel QO100 Bridge mostra o IP do Pluto, `CAT ... listening` e `RX sink: Running`.
2. No WSJT-X/JTDX, abra **Settings / Preferences → Radio** e configure:

   | Campo | Valor |
   | --- | --- |
   | Rig | Hamlib NET rigctl |
   | Network Server | 127.0.0.1:4533 |
   | PTT Method | CAT |
   | Mode | USB |
   | Split Operation | None |

   Se a porta CAT da ponte for diferente, use a mesma porta no Network Server. Mantenha o Rigctl Server original do SDR++ desativado ao usar a ponte. Não compartilhe a porta com outro servidor.

3. Clique em **Test CAT**. A ponte deve mostrar o cliente conectado. Mantenha **Test PTT**, **Tune** e **Enable Tx** desativados nesta verificação.
4. Abra a aba **Audio** e configure:

   | Campo | Dispositivo | Canal |
   | --- | --- | --- |
   | Input | VB-Cable | Left |
   | Output | VB-Cable | Right |

   Os nomes dos dispositivos podem incluir `VB-CABLE`, `CABLE Input` ou `CABLE Output`. Escolha o cabo virtual instalado. O dispositivo de reprodução recebe áudio em CABLE Input e o de gravação o entrega por CABLE Output. Use 48 kHz em ambos no macOS.

5. Salve as configurações. Confira a recepção e as decodificações. No painel da ponte, `Cable input: RX left` deve indicar sinal e `TX right` deve permanecer baixo em repouso.
6. Escolha no WSJT-X/JTDX uma frequência de dial TX dentro do intervalo aceito pela ponte, 2400,040–2400,077 MHz. Confira `Freq. TX` no painel. O RX do SDR++ é sintonizado separadamente conforme o conversor da estação.

Se a versão instalada não oferecer seleção Left/Right, não use Mono sem verificar o mapeamento. Confirme que a saída do WSJT-X chega apenas ao canal direito e a entrada recebe o esquerdo antes de transmitir.

Consulte o [guia oficial do WSJT-X](https://wsjt.sourceforge.io/wsjtx-main_en.html) para os controles de rádio e áudio.

## Painel e estados

| Indicador | Significado |
| --- | --- |
| Pluto Source | Endereço do Pluto selecionado no Source |
| CAT | Endereço, porta e estado do servidor |
| Client | Presença de cliente CAT conectado |
| Freq. TX | Frequência de dial recebida pelo CAT, exibida em MHz |
| TX output | Saída física selecionada, TX1 ou TX2 |
| Gain Pluto | Ganho de hardware aplicado à saída selecionada |
| Cable input | Picos dos dois canais de entrada do cabo virtual, retidos por 1 segundo, com queda de 18 dB/s |
| RX sink | Estado da saída de áudio do Radio |
| Last TX event | Horário e causa do último evento de parada ou erro |

O ganho vai de −89,75 a 0 dB em passos de 0,25 dB. O padrão é −30 dB. Zero é o ganho máximo informado pelo dispositivo, sem equivalência direta em watts. O controle Pwr do WSJT-X altera o áudio, mas a normalização do DSP pode reduzir seu efeito sobre a amplitude RF. Use Gain Pluto para ajustar o ganho de hardware.

## PTT e transmissão

Com o módulo, CAT e Pluto disponíveis, a ponte se arma automaticamente. O TX começa quando recebe PTT pelo CAT e detecta áudio suficiente no canal direito. O PTT OFF encerra a transmissão. Stop no CAT desarma a ponte.

Trocar o Sink do stream Radio ou parar esse stream solicita o desligamento da ponte. O módulo libera o PTT, desarma o TX e encerra o servidor CAT. Para retomar, selecione QO100 RX Left e pressione Start no CAT.

O Bridge salva o último estado de Start/Stop do CAT e o restaura ao abrir o SDR++. O fechamento normal preserva a preferência. Se a troca do Sink interromper o Bridge enquanto o SDR++ estiver aberto, Stop também será salvo.

O monitor independente solicita powerdown por uma conexão IIO separada e cancela o buffer quando detecta uma condição de parada. O limite de transmissão é de 20 segundos. A ponte também interrompe em caso de silêncio prolongado, mudança de frequência ou falha IIO. O intervalo CAT aceito é de 2400,040 a 2400,077 MHz.

A confirmação IIO indica que a escrita de powerdown foi aceita. A queda efetiva da RF precisa ser verificada com instrumentação. Antes de conectar a cadeia de transmissão, valide com carga adequada, potência reduzida e medidor de potência. A autorização e os limites aplicáveis à operação continuam sob responsabilidade do operador.

## Diagnóstico

O arquivo `<perfil ativo do SDR++>/qo100_bridge.log` contém os eventos com horário. Para acompanhar as últimas linhas sem modificar o arquivo

```sh
tail -f "/caminho/do/perfil/qo100_bridge.log"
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

## Escuta simultânea no Mac

Com **QO100 RX Left** selecionado em Sinks → Radio, marque **Listen to SDR audio** e escolha **Listen output**. A opção **Mac default** usa a saída padrão do macOS. Também é possível selecionar um dispositivo estéreo específico.

O volume de Radio do SDR++ controla apenas a escuta. O sinal enviado ao VB-Cable continua com ganho automático independente. O módulo evita selecionar o próprio cabo como saída de escuta. Desmarque a opção para desligar a escuta.

Esses controles pertencem ao QO100 Bridge. Os módulos de áudio originais e o código do SDR++ permanecem inalterados.

## FT8 no QO-100

No WSJT-X Improved, selecione FT8 e mantenha **Monitor** ativo. Em **Decode**, habilite **Full Duplex Mode** para continuar decodificando durante o TX. O SDR++ e o sink QO100 RX Left precisam continuar entregando áudio durante o PTT. Use apenas um aplicativo como controlador CAT/PTT.

Para operação normal, mantenha Auto Seq e Hold Tx Freq ativos. Em **Decode**, Enable AP ajuda com sinais fracos usando informações esperadas do QSO. As marcas `a2` e `a3` indicam o uso de informações prévias, enquanto `?` indica menor confiança. AP pode produzir decodificações falsas. No WSJT-X Improved, **Reduce false decodes** ajuda a filtrar resultados improváveis e pode omitir mensagens reais muito fracas. As linhas filtradas não são gravadas em ALL.TXT. Mantenha **Hide AP information** desativado durante o diagnóstico. Os nomes e a disponibilidade das opções variam por versão.

### Frequência e retorno

A frequência de dial enviada pelo CAT e a frequência de áudio TX se somam em USB. Por exemplo, dial de 2400,060 MHz e áudio de 2130 Hz correspondem a um tom inicial de aproximadamente 2400,062130 MHz e retorno de 10489,562130 MHz. Os demais tons FT8 ocupam uma pequena faixa acima desse valor. A sintonia RX do SDR++ depende do LO do LNB e do offset configurado. Evite aplicar o mesmo offset duas vezes.

Consulte o [bandplan AMSAT-DL](https://amsat-dl.org/en/p4-a-nb-transponder-bandplan-and-operating-guidelines/) e escolha uma frequência livre dentro da faixa digital. Respeite os níveis recomendados em relação aos beacons.

### Chamadas que não avançam

1. Confira se a mensagem recebida é dirigida ao seu indicativo. Observe `?` e as marcas AP antes de assumir que o indicativo está correto. A ausência no QRZ.com, por si só, não comprova erro.
2. Confirme que Auto Seq selecionou a estação e que o relatório TX contém os dois indicativos. Procure a resposta seguinte com `R-xx`, `RR73` ou `73`.
3. Confira se o cliente CAT está conectado, se Freq. TX está correta e se TX output corresponde ao conector físico usado. O log ALL.TXT do WSJT-X pode mostrar 0.000 quando não há frequência válida informada pelo CAT.
4. Compare os horários TX do WSJT-X com `Transmitting on TX1` ou `TX2` no log da ponte. Isso confirma o comando de software, mas não mede RF.
5. Para confirmar o retorno, sintonize a frequência correspondente em um [WebSDR independente](https://eshail.batc.org.uk/nb/) e procure o sinal nos mesmos intervalos. O PSK Reporter mostra a frequência informada pelo software receptor e pode não apresentar a conversão de uplink para downlink.

Use um medidor RF apropriado a 2,4 GHz para medir potência. Para avaliar o cabo, desconecte suas duas pontas do transmissor e da antena e meça S21 com o NanoVNA calibrado e compatível com a frequência. Meça o SWR da antena em S11 com o TX desligado. Nunca conecte a saída RF ativa diretamente ao NanoVNA.
