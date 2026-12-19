# Authentic e Enhanced for Mobile

Para a versão 0.5.2, consulte a [configuração gráfica recomendada](../../README.pt-BR.md#configuração-gráfica-recomendada). A resolução interna de 50% e o Frame Gen desligado são sugestões de ajuste manual para aparelhos com GPU limitada.

Configurações documentadas para a [integração 43bf8fe](../../ports/android/MM3D.md#enhanced-for-mobile). Confira a revisão do APK e os valores salvos. Reaplicar um preset substitui as personalizações correspondentes.

| Configuração | Valor na revisão de integração |
|---|---|
| Escala da cena | Authentic usa 50% das dimensões de saída e Enhanced for Mobile usa 80%. A superfície Android define a referência. |
| Interpolação no Enhanced | 2× visual. Registre a taxa de simulação separadamente da apresentação. |
| Anti-aliasing no Enhanced | SMAA 1× com FXAA como alternativa conforme o suporte. |
| Filtragem no Enhanced | Até 16× de anisotropia e até quatro níveis de mipmap nas texturas elegíveis. |
| Visão e cenário no Enhanced | Campo de visão da cena em 1,10×, distância estendida, orçamento de grama em 80% da referência desktop e reflexos de água em espaço de tela desligados. |

O [SGSR Edge Direction](../optimization/GSR_EDGEDIR.md) depende da composição da cena. Para comparar presets, registre as dimensões internas e de saída, driver, tempos p95/p99, temperatura e aparência do HUD. Consulte o [estado por revisão](../DEVELOPMENT_STATUS.md) antes de transferir esses valores para outra build.
