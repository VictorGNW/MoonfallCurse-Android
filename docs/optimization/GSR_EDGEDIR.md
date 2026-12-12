# SGSR v1 Edge Direction

O [guia da revisão 43bf8fe](../../ports/android/MM3D.md#enhanced-for-mobile) documenta o upscaling espacial da cena 3D. A disponibilidade depende da build e do ponto em que a interface entra na composição. O código de referência está no [Snapdragon Game Super Resolution](https://github.com/SnapdragonGameStudios/snapdragon-gsr/tree/main/sgsr/v1).

## Ordem da composição na revisão de integração

1. Renderizar a cena na resolução interna e resolver o SMAA quando ativo.
2. Aplicar EdgeDir na composição Vulkan quando houver um limite identificado antes do HUD. Se a variante falhar ao inicializar ou não houver uma separação adequada, usar a escala bilinear.
3. Compor o HUD separado e os controles de toque depois da ampliação.

## Validação
Comparar saída nativa, escala convencional e EdgeDir com mesma resolução de entrada/saída, cena, AA e temperatura. Medir tempo do pass, P95/P99, energia, uso de memória, artefatos em vegetação/diagonais, halos e shimmering. Validar Adreno stock/Turnip quando disponíveis, Mali e Xclipse separadamente.

Não impor configurações gerais baseadas apenas no Edge 60. Consulte o [protocolo de comparação](GSR_VALIDATION.md) e os [avisos de terceiros](../../THIRD_PARTY_NOTICES.md).
