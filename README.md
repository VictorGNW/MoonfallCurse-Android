# Moonfall Curse Android

Moonfall Curse é um port experimental de **The Legend of Zelda: Majora’s Mask 3D** para Android. Usa o runtime [TriAevum](https://github.com/coccofresco/TriAevum), recompilação AOT para ARM64, renderização Vulkan via NRI e controles de toque.

## Baixar e instalar

**Pré-release atual:** 0.5.0-beta.1 · Desempenho móvel. No GitHub, ela está sob a tag `v0.5.0-alpha.2-mobile-performance`.

[**Baixar APK ARM64**](https://github.com/VictorGNW/MoonfallCurse-Android/releases/download/v0.5.0-alpha.2-mobile-performance/Moonfall-Curse-Android-v0.5.0-alpha.2-mobile-performance-arm64.apk) · [Notas da versão e SHA-256](https://github.com/VictorGNW/MoonfallCurse-Android/releases/tag/v0.5.0-alpha.2-mobile-performance)

1. Use um aparelho ARM64 com **Android 10 ou mais recente**, **Vulkan 1.2 ou mais recente** e suporte à apresentação Vulkan.
2. Instale o APK e abra o Moonfall Curse.
3. Na primeira execução, selecione no Forge um dump descriptografado compatível, extraído da sua própria cópia do jogo, e aguarde a preparação. A ROM é fornecida pelo usuário.

## Recursos da pré-release

- **Gráficos:** tela cheia com resolução de saída detectada automaticamente. Os presets **Authentic** e **Enhanced for Mobile** usam escalas internas de 50% e 80%, respectivamente. Reaplique o preset para atualizar configurações salvas.
- **Imagem:** SGSR Edge Direction nos modos compatíveis, com ampliação da cena 3D antes da composição da interface. A filtragem usa até 16× de anisotropia e quatro níveis de mipmap, conforme a textura e a GPU.
- **Mods e traduções:** o instalador reconhece mods RomFS e pacotes de texturas em pastas internas do ZIP.
- **Driver:** Mesa Turnip 26.3.0 R5 integrado para Adreno compatível, com retorno ao driver do sistema em caso de falha na inicialização.

## Desempenho e compatibilidade

A pré-release passou por verificação de assinatura do APK e dos arquivos do Forge. Uma build de desenvolvimento foi instalada sobre a anterior no **Motorola Edge 60 (Mali-G615)**. Ainda faltam medições comparativas de tempo de GPU e validação dessa pré-release em Adreno 610 e Xclipse.

O branch `MM3D-Android` também traz ajustes posteriores no cache de pipelines NRI e nos logs de misses de shaders PICA. Esses ajustes aguardam um APK e medições em hardware. O renderizador **Legacy Vulkan 1.1** segue no [roadmap](docs/renderer/LEGACY_VULKAN_1_1.md).

## Compilar e relatar problemas

- [GitHub Actions](https://github.com/VictorGNW/MoonfallCurse-Android/actions/workflows/android-apk-artifact.yml) gera o APK como artefato da execução. A [build completa](docs/ANDROID_ACTIONS_BUILD.md) exige o pacote privado de insumos de compilação e, para o APK assinado, as configurações de assinatura do APK e do Forge. A [execução do commit `adba6f9`](https://github.com/VictorGNW/MoonfallCurse-Android/actions/runs/47460793427) pulou a compilação por falta desses insumos e configurações.
- Ao [relatar um problema](https://github.com/VictorGNW/MoonfallCurse-Android/issues), inclua a versão do APK ou commit, modelo do aparelho, Android, GPU e driver, passos para reproduzir e o diagnóstico do TriAevum.
- Consulte o [índice técnico](docs/INDEX.md), o [estado do desenvolvimento](docs/DEVELOPMENT_STATUS.md) e o [guia de build Android](ports/android/MM3D.md).

## Créditos e licenças

O projeto usa o [TriAevum](https://github.com/coccofresco/TriAevum) e o overlay de toque do [Azahar](https://github.com/azahar-emu/azahar). O [MM3D-PC](https://github.com/Volpe34/MM3D-PC) serviu de base para o protótipo MM3D-Mobile. Consulte os [avisos de terceiros](THIRD_PARTY_NOTICES.md) e o [escopo das licenças](LICENSE_SCOPE.md).

Moonfall Curse é um projeto de fãs não oficial. Majora’s Mask 3D e seus assets pertencem aos respectivos titulares. Mantenha ROMs, dados extraídos do jogo, chaves e arquivos de título gerados localmente em privado.
