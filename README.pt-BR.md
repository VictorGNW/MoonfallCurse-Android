<p align="center">
  <img src="docs/assets/moonfall-curse.png" width="100%" alt="Moonfall Curse Android">
</p>

<h1 align="center">The Legend of Zelda: Majora’s Mask 3D</h1>
<p align="center">Uma versão nativa para Android com controles de toque e renderização Vulkan, baseada no <a href="https://github.com/coccofresco/TriAevum">TriAevum</a>.</p>
<p align="center"><a href="README.md">English</a> ◆ <strong>Português</strong></p>

<p align="center">
  <a href="https://github.com/VictorGNW/MoonfallCurse-Android/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/release/VictorGNW/MoonfallCurse-Android?style=flat-square&amp;labelColor=251834&amp;color=bb5814"></a>
  <a href="https://github.com/VictorGNW/MoonfallCurse-Android/releases"><img alt="Release asset downloads" src="https://img.shields.io/github/downloads/VictorGNW/MoonfallCurse-Android/total?style=flat-square&amp;labelColor=251834&amp;color=087870"></a>
  <img alt="Android 10+ ARM64" src="https://img.shields.io/badge/Android_10%2B-ARM64-7051ac?style=flat-square&amp;logo=android&amp;logoColor=61eedf&amp;labelColor=251834">
</p>

<p align="center">
  <strong><a href="https://github.com/VictorGNW/MoonfallCurse-Android/releases/download/v0.5.2/Moonfall-Curse-0.5.2-arm64.apk">↓ Baixar APK ARM64 · 0.5.2</a></strong> ◆
  <a href="https://github.com/VictorGNW/MoonfallCurse-Android/releases/tag/v0.5.2">Notas e SHA-256</a> ◆
  <a href="https://github.com/VictorGNW/MoonfallCurse-Android/issues/new/choose">Relatar problema</a>
</p>

> [!WARNING]
> **Esta versão para Android ainda é experimental.** O port foi desenvolvido em pouco tempo e os testes de gameplay cobriram apenas o início da história. Podem ocorrer falhas gráficas, travamentos ou bugs que impeçam o progresso em áreas ainda não testadas.
>
> Faça backups regulares dos seus saves. Se encontrar um bug, [relate o problema nas Issues](https://github.com/VictorGNW/MoonfallCurse-Android/issues), especialmente se acontecer mais adiante na história. Informe onde estava e o que fez antes da falha.

## Instalação

1. Use Android 10 ou superior em ARM64. O renderizador moderno requer Vulkan 1.2 ou superior e suporte à apresentação na tela.
2. Faça backup dos saves. A versão oficial atualiza a 0.5.1 com a mesma assinatura. Se você usou o Moonfall FG, exporte os saves pelo menu de backups do aplicativo de teste e importe na versão oficial.
3. Abra **Moonfall Curse** e selecione no Forge uma imagem descriptografada do seu próprio cartucho europeu ou americano USA v1.1. O APK não inclui o jogo. A primeira preparação dos shaders pode demorar.

## Configuração gráfica recomendada

**O jogo exige bastante da GPU.** Antes de jogar, confira as opções gráficas no menu do jogo, inclusive depois de atualizar ou aplicar um preset. Os valores salvos podem ser diferentes dos recomendados abaixo.

Para **MediaTek Dimensity das séries 6000 e 7000, Snapdragon 860 e chips de desempenho inferior**, comece com estes ajustes.

| Opção no menu | Valor recomendado | Efeito |
|---|---|---|
| Internal resolution | **50%** | Reduz a carga da GPU e mantém o jogo em tela cheia. |
| Frame rate | **Original 30 FPS** | Desativa a geração de quadros intermediários (Frame Gen). |
| Anti-aliasing | **FXAA** | Suaviza o serrilhado nas bordas. |
| SGSR v1 (Edge Direction) | **Ativado** | O Snapdragon Game Super Resolution amplia a cena 3D antes de desenhar a interface. |

Para melhorar a imagem em resoluções internas baixas, experimente **FXAA e SGSR juntos**. Se o jogo mantiver 30 FPS em áreas movimentadas, aumente a resolução interna em passos de 5 pontos percentuais. Se houver quedas de desempenho, volte ao último valor estável. O modo **Interpolated 2x** exige processamento adicional e pode não atingir 60 FPS.

## Driver da GPU

O APK oficial inclui **Turnip e PanVK**. No Edge 60 com Mali-G615, o modo automático usa o driver do sistema. Para experimentar o PanVK nesse aparelho, use **Driver da GPU → Importar ZIP do PanVK** com um pacote compatível.

| GPU | Seleção automática |
|---|---|
| Adreno série 600 | Turnip 26.3.0 |
| Mali-G57, G68 e G78 com páginas de 4 KiB | PanVK faux123 2.0.0 experimental |
| Outras GPUs, incluindo Xclipse e Mali-G615 | Driver do sistema |

Em builds desta revisão, a opção **Testar PanVK faux123 2.0.0 integrado (experimental)** também aparece em Mali-G77, G610, G615 e G710 com páginas de 4 KiB. Veja o [guia de teste do PanVK](docs/renderer/PANVK.md).

O menu **Driver da GPU** permite voltar ao sistema e importar pacotes compatíveis em Mali e Adreno. Importe apenas ZIPs de confiança. A escolha manual tem prioridade. A troca de driver pode exigir uma nova preparação dos pipelines. Consulte o [guia de compatibilidade](ports/android/MM3D.md#custom-vulkan-drivers-on-android-arm64).

## Traduções e pacotes HD

Use **Adicionar mod RomFS** para a tradução e **Adicionar texturas personalizadas** para o pacote HD. A prioridade da tradução vale para arquivos substituídos da interface e para texturas CTXB identificadas em pacotes com hash moderno. Confira os [formatos e limites](docs/TRIAEVUM_ENHANCEMENTS.md).

## Estado dos testes

O Forge concluiu a preparação do jogo no Edge 60 em uma versão de teste. Os [resultados por revisão](docs/PROGRESSO.md) identificam o APK usado em cada medição. A versão oficial ainda precisa de testes em mais aparelhos e em áreas avançadas da história.

Consulte a [compatibilidade de GPUs](docs/GPU_COMPATIBILITY.md), os [problemas conhecidos](docs/KNOWN_ISSUES.md) e o [roteiro de validação](docs/TEST_MATRIX.md). Para contribuir com o renderizador, veja a [arquitetura híbrida](docs/renderer/HNR.md) e o [guia de medições](docs/renderer/MOBILE_VALIDATION.md).

## Como relatar um bug

Procure o problema nas [Issues](https://github.com/VictorGNW/MoonfallCurse-Android/issues). Se já houver um relato, acrescente os detalhes da sua experiência. Caso contrário, [abra uma nova issue](https://github.com/VictorGNW/MoonfallCurse-Android/issues/new/choose) com as informações abaixo.

- **Onde aconteceu** — área, missão ou momento da história, incluindo o que deveria acontecer e o que aconteceu de fato.
- **Como reproduzir** — passos até a falha e se ela se repete depois de reabrir o jogo.
- **Aparelho** — modelo, versão do Android, chip ou GPU e driver ativo.
- **Jogo** — versão do APK, região do cartucho, resolução interna, Frame Gen e eventuais traduções, mods ou texturas HD.

Se possível, anexe uma captura de tela ou o relatório do menu **Diagnóstico**. Remova dados pessoais e não publique ROMs, saves, chaves ou arquivos extraídos do jogo.

## Compilação e contribuição

[Histórico de mudanças](CHANGELOG.md) · [Documentação](docs/INDEX.md)

Veja [como contribuir](CONTRIBUTING.md). Para compilar, consulte o [guia do Moonfall Curse](ports/android/MM3D.md) e o [processo de assinatura](docs/TRIAEVUM_ANDROID_RELEASE.md). A árvore pública sozinha não contém todos os insumos do APK completo.

## Créditos e licenças

O projeto usa o [TriAevum](https://github.com/coccofresco/TriAevum) e o overlay de toque do [Azahar](https://github.com/azahar-emu/azahar). O [MM3D-PC](https://github.com/Volpe34/MM3D-PC) serviu de base para o protótipo MM3D-Mobile. Consulte os [avisos de terceiros](THIRD_PARTY_NOTICES.md) e o [escopo das licenças](LICENSE_SCOPE.md).

Moonfall Curse é um projeto de fãs não oficial. Majora’s Mask 3D e seus assets pertencem aos respectivos titulares. Mantenha ROMs, dados extraídos do jogo, chaves e arquivos de título gerados localmente em privado.
