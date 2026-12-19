# Como contribuir com o Moonfall Curse Android

## Relatar uma falha

Confira os [problemas conhecidos](docs/KNOWN_ISSUES.md) e pesquise nas [Issues](https://github.com/VictorGNW/MoonfallCurse-Android/issues?q=is%3Aissue). Se encontrar o mesmo problema, acrescente sua experiência ao relato existente. Para um caso novo, [escolha o formulário](https://github.com/VictorGNW/MoonfallCurse-Android/issues/new/choose) que melhor descreve o sintoma.

| Formulário | Exemplos |
|---|---|
| Jogo, controles e mods | Uma missão não avança, o toque falha ou a textura HD cobre a tradução. |
| Gráficos e desempenho | A tela fica preta com som, aparecem artefatos ou o Frame Gen oscila. |
| Instalação e Forge | O Android recusa a atualização ou a verificação de arquivos falha. |

Se não souber a causa, descreva o que viu. Para sugerir uma melhoria, abra uma issue em branco e explique o que gostaria de fazer no aplicativo.

## Testar uma mudança

Faça backup dos saves e [identifique o APK](docs/DEVELOPMENT_STATUS.md). Anote a versão, o aparelho e o driver ativo. Ao comparar configurações, repita a mesma cena e altere uma opção por vez. Registre se foi a primeira execução após a instalação. Veja a [matriz de testes](docs/TEST_MATRIX.md).

Revise capturas e logs antes de publicar. Remova dados pessoais, credenciais e caminhos privados. Mantenha ROMs, saves, arquivos extraídos, bibliotecas proprietárias e chaves fora das Issues e dos commits.

## Enviar uma alteração

1. Crie uma branch a partir de `MM3D-Android` no seu fork. Mantenha cada proposta focada em um problema.
2. Consulte o [índice técnico](docs/INDEX.md) e escolha a [verificação adequada](docs/BUILD_ANDROID.md). Para mudanças de texto, confira os links e a prévia do Markdown.
3. Se alterar o renderizador, descreva os recursos Vulkan exigidos e o comportamento em aparelhos sem esses recursos. Separe resultados medidos de hipóteses.
4. Abra um pull request para `MM3D-Android`. Vincule a issue, descreva o resultado dos testes e diga o que ficou pendente. Para código de terceiros, inclua origem, revisão e licença conforme o [escopo do projeto](LICENSE_SCOPE.md).
