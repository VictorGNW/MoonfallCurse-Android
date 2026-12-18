# Acompanhamento de upstream e forks

Em 18/12/2026, a consulta ao upstream TriAevum retornou [672d13f1](https://github.com/coccofresco/TriAevum/commit/672d13f15cb336bc7651c861d23cf45924a9f936). A revisão Android partiu de [7f0124d2](https://github.com/VictorGNW/MoonfallCurse-Android/commit/7f0124d257eefb891cb04c2c0ff7faeabe1806d0). As mudanças de preparação, memória, transferências Vulkan e ritmo de apresentação foram locais. Nenhum commit externo foi importado nesta rodada.

As demais referências da tabela registram a consulta de 22/11/2026 e precisam de nova comparação antes de qualquer importação.

| Projeto | Por que acompanhar |
|---|---|
| [TriAevum](https://github.com/coccofresco/TriAevum) | Upstream de shaders, PICA, pipelines e Vulkan |
| [MoonfallCurse-Android (alvo)](https://github.com/VictorGNW/MoonfallCurse-Android) | Branch MM3D-Android |
| [contatg/MoonfallCurse-Android](https://github.com/contatg/MoonfallCurse-Android) | PR Turnip; branches principais estavam idênticas no commit 3509aab na comparação |
| [Ys-Andro/TriAevum](https://github.com/Ys-Andro/TriAevum) | Mudança em TriAevumSurface.java; comparar antes de importar |
| [TriAevum-Switch](https://github.com/JohnUzoka/TriAevum-Switch) | Ideias de touch/gyro; código bastante divergente |
| [GiovanniDrago/TriAevum](https://github.com/GiovanniDrago/TriAevum) | Ferramentas de agentes; evitar gameplay automático |
| [MM3D-PTBR-TriAevum](https://github.com/XandasL/MM3D-PTBR-TriAevum) | Localização, fora da prioridade de performance |

Regra: registrar SHA base/head, diff, arquivos, evidências, licença, impacto entre GPUs, teste mínimo e decisão (aproveitar/adaptar/descartar). Não importar commits apenas por serem recentes.
