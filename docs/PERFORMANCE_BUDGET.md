# Orçamento e critérios de desempenho

**Metas de análise, não resultados obtidos.**
- Alvo de 30 FPS: 33,33 ms/frame; 60 FPS: 16,67 ms/frame.
- Coletar P50/P95/P99, hitches >1,5x e >3x orçamento, tempo de CPU e GPU quando disponível.
- Contabilizar shader misses, compilação de pipelines, submissão e espera da apresentação.
- Acompanhar alocações Vulkan simultâneas, memória, tamanho do cache e crescimento ao longo da sessão.
- Medir consumo sustentado e tendência térmica quando disponíveis.
- Não confundir FPS simulados, renderizados e apresentados, especialmente com frame generation.
- Comparar no mesmo cenário, resolução, aquecimento e driver; nunca generalizar uma GPU para as outras.

## Meta de GPU para o renderizador híbrido no Android

| Aparelho | Escala de resolução interna | P95 do tempo de GPU por quadro |
| --- | ---: | ---: |
| Edge 60, aparelho de referência | 100% | ≤ 27 ms |
| Aparelhos menos potentes, incluindo Helio G99 quando disponível | 50% | ≤ 27 ms |

O alvo é de 30 FPS renderizados. O orçamento total de 33,33 ms por quadro deixa 6,33 ms de folga em relação à meta de GPU. A fluidez também depende do tempo de CPU e da cadência de apresentação.

Verificar a meta em cada aparelho com uma resolução de saída fixa durante o teste. Registrar a escala e as dimensões internas efetivas, repetir o mesmo cenário com o mesmo preset e medir após o aquecimento, com geração de quadros desligada. A meta do Edge 60 e a meta dos aparelhos menos potentes exigem medições próprias, pois o custo de geometria, cópias e sincronização também depende do aparelho e do driver.
