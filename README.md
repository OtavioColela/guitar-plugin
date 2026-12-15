# Guitar Plugin

Processador completo de guitarra (pedais, amplificadores, gabinetes, efeitos), em C++20 com JUCE 9.

## Status das etapas

| # | Etapa | Status |
|---|-------|--------|
| 1 | Engine e cadeia de sinal | ✅ concluída |
| 2 | Input e Noise Gate | ⏳ Input pronto, Noise Gate pendente |
| 3 | Pedais (Overdrive, Distortion) | — |
| 4 | Amplificadores (High Gain, Clean, Crunch) | — |
| 5 | Gabinetes e microfones simulados | — |
| 6 | Chorus e Delay | — |
| 7 | Reverb | — |
| 8 | Equalizador paramétrico 6 bandas | — |
| 9 | Integração e testes gerais | — |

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
./build/Snapshot_artefacts/Release/Snapshot ui.png         # imagem da interface
```

## Licenças para venda

- **JUCE:** plano Starter gratuito até US$ 20 mil de receita por ano. Acima disso, Indie ou Pro.
- **VST3 SDK:** MIT desde a versão 3.8.
- **Distribuição no Mac:** assinatura e notarização exigem conta Apple Developer.
- **Nomes:** não usar marcas de terceiros (amps, pedais, DAWs) no produto.
