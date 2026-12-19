# Moonfall Curse Android

Port experimental de **The Legend of Zelda: Majora’s Mask 3D** para Android, baseado no [TriAevum](https://github.com/coccofresco/TriAevum). O jogo usa código recompilado antecipadamente para ARM64, SDL2 para janela e entrada, controles de toque e renderização Vulkan via NRI.

[Progresso, testes e limitações](docs/PROGRESSO.md) · [Baixar versões publicadas](https://github.com/VictorGNW/MoonfallCurse-Android/releases) · [Guia de compilação](ports/android/MM3D.md) · [Documentação desta revisão](docs/INDEX.md) · [Relatar problema](https://github.com/VictorGNW/MoonfallCurse-Android/issues)

## Moonfall Curse 0.5.2

**[Baixar APK ARM64](https://github.com/VictorGNW/MoonfallCurse-Android/releases/download/v0.5.2/Moonfall-Curse-0.5.2-arm64.apk)** · [Notas e SHA-256](https://github.com/VictorGNW/MoonfallCurse-Android/releases/tag/v0.5.2) · [Histórico de mudanças](CHANGELOG.md)

## Instalação

1. Use Android 10 ou superior em ARM64. O renderizador moderno requer Vulkan 1.2 ou superior e suporte à apresentação na tela.
2. Faça backup dos saves. A versão oficial atualiza a 0.5.1 com a mesma assinatura. Se você usou o Moonfall FG, exporte os saves pelo menu de backups do aplicativo de teste e importe na versão oficial.
3. Abra **Moonfall Curse** e selecione no Forge uma imagem descriptografada do seu próprio cartucho europeu ou americano USA v1.1. O APK não inclui o jogo. A primeira preparação dos shaders pode demorar.

## Driver da GPU

| GPU | Seleção automática |
|---|---|
| Adreno série 600 | Turnip 26.3.0 |
| Mali-G57, G68 e G78 com páginas de 4 KiB | PanVK faux123 2.0.0 experimental |
| Outras GPUs, incluindo Xclipse e Mali-G615 | Driver do sistema |

O menu **Driver da GPU** permite voltar ao sistema e importar pacotes compatíveis em Mali e Adreno. Importe apenas ZIPs de confiança. A escolha manual tem prioridade. A troca de driver pode exigir uma nova preparação dos pipelines. Consulte o [guia de compatibilidade](ports/android/MM3D.md#custom-vulkan-drivers-on-android-arm64).

## Traduções e pacotes HD

Use **Adicionar mod RomFS** para a tradução e **Adicionar texturas personalizadas** para o pacote HD. A prioridade da tradução vale para arquivos substituídos da interface e para texturas CTXB identificadas em pacotes com hash moderno. Confira os [formatos e limites](docs/TRIAEVUM_ENHANCEMENTS.md).

## Renderização móvel experimental

A principal `MM3D-Android` usa geometria nativa e materiais especializados para desenhos compatíveis. Os demais continuam pelo caminho geral PICA. A revisão de código [b6901a47](https://github.com/VictorGNW/MoonfallCurse-Android/commit/b6901a47af680636ddc514aeedca09de82e3633c) também separa o SGSR puro do SGSR com FXAA e prioriza a preparação dos pipelines mais lentos da sessão anterior.

O APK de teste dessa revisão foi instalado no Edge 60. A [primeira medição em jogo](docs/PROGRESSO.md) cobre 7.440 quadros e registra uma pausa de 1,12 segundo na criação de um pipeline. Para testar ou criar um fork, consulte o [guia de validação e integração](docs/renderer/MOBILE_VALIDATION.md), o [renderizador híbrido](docs/renderer/HNR.md) e as [otimizações de memória compartilhada](docs/optimization/MOBILE_UMA.md).

## O que está em desenvolvimento

Na integração de 17/12/2026, o renderizador volta a tentar pipelines adiados por incompatibilidade temporária e libera gradualmente imagens ociosas sob pressão de memória. A captura e a interpolação compartilham até duas threads auxiliares. A seleção depende dos núcleos disponíveis. O jogo mantém a ordem dos desenhos e recorre ao caminho PICA geral quando necessário.

Em 18/12/2026, o [Forge](docs/optimization/PIPELINE_CACHE.md) passou a resolver as 72 entradas fixas modernas pelo catálogo embutido, incluindo SGSR com e sem FXAA. O renderizador prioriza os shaders do quadro atual, agrupa envios de mipmaps quando há espaço e reduz trabalho opcional sob pressão térmica severa. A criação de pipelines pelo driver ainda pode causar pausas.

O [guia de validação](docs/renderer/MOBILE_VALIDATION.md) mostra como comparar duas sessões. Ainda faltam dados físicos desta integração em Mali, Adreno e Xclipse. O caminho de compatibilidade Vulkan 1.1 permanece experimental.

## Diagnóstico e contribuição

Ao abrir uma issue, informe versão ou SHA, aparelho, Android, GPU, driver, resolução interna, preset e modo de interpolação. Para travamentos, diga se a pausa se repete na segunda execução. Anexe o diagnóstico TriAevum após remover dados pessoais. Mantenha ROMs, saves, chaves e arquivos gerados do jogo em privado.

Para compilar, consulte o [guia do Moonfall Curse](ports/android/MM3D.md) e o [processo de assinatura](docs/TRIAEVUM_ANDROID_RELEASE.md). A árvore pública sozinha não contém todos os insumos do APK completo.

## Créditos e licenças

O projeto usa o [TriAevum](https://github.com/coccofresco/TriAevum) e o overlay de toque do [Azahar](https://github.com/azahar-emu/azahar). O [MM3D-PC](https://github.com/Volpe34/MM3D-PC) serviu de base para o protótipo MM3D-Mobile. Consulte os [avisos de terceiros](THIRD_PARTY_NOTICES.md) e o [escopo das licenças](LICENSE_SCOPE.md).

Moonfall Curse é um projeto de fãs não oficial. Majora’s Mask 3D e seus assets pertencem aos respectivos titulares. Mantenha ROMs, dados extraídos do jogo, chaves e arquivos de título gerados localmente em privado.
