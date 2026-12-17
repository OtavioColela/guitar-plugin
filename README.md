# Guitar Plugin

Processador completo de guitarra (pedais, amplificadores, gabinetes, efeitos), em C++20 com JUCE 9.

## Status das etapas

| # | Etapa | Status |
|---|-------|--------|
| 1 | Engine e cadeia de sinal | ✅ |
| 2 | Input e Noise Gate | ✅ |
| 3 | Pedais (Overdrive, Distortion) | ✅ |
| 4 | Amplificadores (High Gain, Clean, Crunch) | ✅ |
| 5 | Gabinetes, falantes e microfones simulados | ✅ |
| 6 | Chorus e Delay | ✅ |
| 7 | Reverb | ✅ |
| 8 | Equalizador paramétrico 6 bandas | ✅ |
| 9 | Integração e testes gerais | ✅ |
| 10 | Interface gráfica, presets, A/B, afinador, bypass | ✅ |
| 11 | High Gain remodelado a partir de gravações reais (DI + amp em 23 ajustes) | ✅ (112 testes automáticos) |

## Interface

Janela de 1200x800 (tamanho ajustável de 75% a 150% na engrenagem), com 7 telas navegáveis pela
cadeia de sinal no topo: Rig (visão geral), Pedais, Amplificador (High Gain / Clean / Crunch),
Gabinete e microfone (arraste o mic sobre o cone), Chorus e Delay, Reverb e EQ (arraste as bandas
no gráfico; roda do mouse ajusta o Q). Todos os controles estão ligados aos parâmetros reais.

Recursos do cabeçalho:
- **Presets:** 10 de fábrica + os do usuário (salvos em `GuitarPlugin/Presets/*.gpreset` na pasta
  de dados do usuário). Setas, lista e SALVAR. Um `*` indica preset modificado.
- **A/B:** duas memórias para comparar timbres.
- **Afinador:** detecção YIN (precisão < 1 cent), silencia a saída enquanto aberto (configurável).
- **Bypass:** ligado ao botão de bypass da DAW, com crossfade e latência compensada.

Fontes: Inter e Barlow Condensed (licença SIL OFL, em `Resources/Fonts`).

## Módulos

| Módulo | Controles | Como funciona |
|---|---|---|
| Input | Gain | Ganho suavizado + bloqueio de DC |
| Noise Gate | On, Threshold, Hysteresis, Attack, Hold, Release, Range | Histerese + hold para não picotar notas; rampas em dB |
| Overdrive | On, Drive, Tone, Level, Clipping (sim./assim.) | Circuito de op-amp com diodos na realimentação; graves não saturam (passa-altas de 720 Hz no ramo de clipagem); oversampling 4x |
| Distortion | On, Gain, Tone, Level, Blend | Op-amp de ganho alto com banda limitada + diodos para o terra; tanh com anti-aliasing (ADAA) e oversampling 8x |
| Ordem dos pedais | Overdrive > Distortion ou o inverso | Troca com fade de 8 ms |
| Amp High Gain | Gain, Bass, Mid, Treble, Presence, Master | 4 estágios de triodo em cascata com EQ, presença, master e sag ajustados automaticamente (CMA-ES) a 23 gravações do amp real, mais EQ de saída medido para que, com a caixa padrão, soe como as gravações; ferramentas em `tools/hgfit` |
| Amp Clean | Volume, Bass, Mid, Treble, Bright, Master | Tone stack americano logo após o 1º estágio, muito headroom, cap de brilho no volume |
| Amp Crunch | Input (High/Low), Preamp Gain, Bass, Mid, Treble, Presence, Master | Catodo parcialmente desacoplado, cap de brilho no ganho, estágio polarizado frio, tone stack britânico |
| Gabinete | On, Cabinet (4), Speaker (5), Mic (3), Position, Distance, Mic Level | IR de fase mínima gerada por modelo (caixa + falante + mic + posição + proximidade + reflexão do chão), convolução de latência zero |
| Chorus | On, Rate, Depth, Tone, Effect Level, Mix | Linha modulada estilo BBD, estéreo com LFO invertido |
| Delay | On, Time, Sync, Division, Feedback, Tone, Effect Level, Mix, Ping-Pong, Tap | Sync com o BPM da DAW, tap tempo, feedback saturado (não explode), troca de tempo sem clique |
| Reverb | On, Type (Room/Hall/Plate/Chamber/Spring), Decay, Pre-Delay, Size, Damping, Diffusion, Modulation, Low Cut, High Cut, Width, Dry, Wet, Mix | FDN 8 linhas com RT60 exato; mola com dispersão por allpass |
| EQ | On + 6 bandas: On, Type, Freq, Gain, Q, Slope | Filtros de estado variável; HP/LP de 12 a 48 dB/oitava; troca de tipo sem clique |
| Output | Level, Limiter, Ceiling | Limitador de pico de segurança |

Todos os amps rodam com oversampling 8x (a 44,1/48 kHz). Os tone stacks são a função de transferência
exata do circuito, derivada simbolicamente e conferida contra simulação do circuito (erro 0,000 dB).

## Arquitetura

```
Entrada (mono ou estéreo -> somada em mono)
  │
  ├─ MONO ──── 1 Input ─ 2 Noise Gate ─ 3 Pedais ─ 4 Amp ─ 5 Gabinete/Mic
  │
  └─ ESTÉREO ─ 6 Chorus ─ 7 Delay ─ 8 Reverb ─ 9 EQ ─ 10 Output (limitador)
                                                          │
                                      Saída (mono ou estéreo)
```

- `Source/Engine/Module.h`: interface comum (prepare / reset / process / latência).
- `Source/Engine/ModuleSlot.h`: liga/desliga por crossfade de 15 ms. O caminho sem efeito
  é atrasado pela latência do módulo, então a latência total não muda ao ligar ou desligar.
  Módulo desligado não gasta CPU.
- `Source/Engine/Engine.cpp`: cadeia fixa. A guitarra é processada em mono até o gabinete
  (metade da CPU) e os efeitos são processados em estéreo. Blocos de qualquer tamanho.
  Se algum módulo gerar NaN ou Inf, o bloco é silenciado e a cadeia reiniciada.
- `Source/Engine/Params.*`: todos os parâmetros (IDs estáveis, automatizáveis, salvos no projeto).
- `Source/Modules/`: um arquivo por módulo.

Regras da thread de áudio: sem alocação, sem locks, sem I/O em `process()`.

## Compilar

```bash
git clone --recurse-submodules <url-do-repo>
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

- **macOS:** Xcode 14 ou mais novo. Gera VST3, AU e Standalone. Para binário universal, use
  `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"`.
- **Windows:** Visual Studio 2022. Gera VST3 e Standalone.
- **Linux:** veja as dependências em `.github/workflows/build.yml`.

Os plugins ficam em `build/GuitarPlugin_artefacts/Release/`.

### Instalar no Mac

1. Baixe o `Instalador-macOS` em **Actions → última execução verde → Artifacts** e descompacte.
2. Dê dois cliques no `Guitar-Plugin-<versão>-macOS.pkg`. Como ainda não é assinado pela Apple,
   o Mac vai bloquear: clique em **Concluído**, abra **Ajustes do Sistema → Privacidade e
   Segurança**, role até o aviso do Guitar Plugin e clique em **Abrir Mesmo Assim**.
3. Siga o instalador. Ele coloca:
   - VST3 em `/Library/Audio/Plug-Ins/VST3` (Ableton, Cubase, Reaper, Studio One…)
   - Audio Unit em `/Library/Audio/Plug-Ins/Components` (Logic, GarageBand)
   - app Standalone em `/Applications` (toca sem DAW)

Com uma conta Apple Developer, basta definir `CODESIGN_ID` e notarizar para o instalador abrir
direto, sem o passo 2.

### Builds automáticos

A cada push, o GitHub Actions compila para macOS, Windows e Linux, roda os testes, valida o
VST3 com o pluginval e o AU com o auval (Mac). Os plugins prontos ficam em **Actions → execução →
Artifacts**.

Os builds ainda não são assinados. No Mac, depois de copiar para `~/Library/Audio/Plug-Ins/`, rode
`xattr -cr ~/Library/Audio/Plug-Ins/VST3/"Guitar Plugin.vst3"` (e o mesmo para o `.component`).

## Testes

```bash
./build/EngineTests_artefacts/Release/EngineTests          # suíte completa
./build/Render_artefacts/Release/Render di.wav out.wav in_gain=6   # processa um WAV
./build/EngineTests_artefacts/Release/EngineTests amps     # só um grupo: engine, gate, pedals, amps, cab, chorus, delay, reverb, eq, integration
./build/Demos_artefacts/Release/Demos demos                # gera WAVs de exemplo dos timbres
./build/Snapshot_artefacts/Release/Snapshot ui.png         # imagem da interface
```

## Licenças para venda

- **JUCE:** plano Starter gratuito até US$ 20 mil de receita por ano. Acima disso, Indie ou Pro.
- **VST3 SDK:** MIT desde a versão 3.8.
- **Distribuição no Mac:** assinatura e notarização exigem conta Apple Developer.
- **Nomes:** não usar marcas de terceiros (amps, pedais, DAWs) no produto.
