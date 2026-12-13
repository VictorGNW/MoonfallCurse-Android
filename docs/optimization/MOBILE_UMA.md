# Memória compartilhada no Android

A política de alocação móvel exige uma GPU integrada e pelo menos um tipo Vulkan local ao dispositivo, visível e coerente para o host. O seletor exclui memória protegida e preguiçosa e respeita a máscara de cada recurso. A leitura pela CPU continua preferindo memória com cache. O backend consulta a topologia de tipos uma vez por seleção de dispositivo. O orçamento de memória continua dinâmico.

## Reservas e vida útil

| Uso | Capacidade inicial por slot UMA | Crescimento e liberação |
|---|---:|---|
| Vértices e transferências Vulkan | 16 MiB | Cresce sob demanda. Volta a 16 MiB após 300 reutilizações do slot com até 8 MiB usados. |
| Upload de texturas NRI | 8 MiB | Aceita buffers adicionais. Libera o excedente após 120 reutilizações do slot sem uso recente do excedente. |
| Uniformes | 4 MiB | Mantém o tamanho original. Duas referências ao mesmo bloco de vértices usam um único offset. |
| Conversão de BCn para ASTC | Alocação sob demanda | Até 2 MiB de entrada e 512 KiB de saída reutilizáveis por slot. Liberação após 60 reutilizações ociosas. Cargas maiores seguem pelo caminho dedicado. |

São dois slots. A soma das duas primeiras linhas muda de 256 para 48 MiB de capacidade inicial quando o NRI está ativo e sem substituição manual de tamanho. As reservas não medem RSS, PSS ou consumo total de memória. A realocação pode aumentar o pico temporariamente. A reciclagem espera a fence do slot.

A geometria persistente com identidade, versão e assinatura de layout iguais pode compartilhar um buffer entre slots. A gravação de uma versão diferente exige uma alocação exclusiva. Referências anteriores no mesmo quadro continuam vivas até a conclusão do trabalho. A conversão para float4 reusa a faixa original quando o layout já é idêntico. Outros formatos são convertidos diretamente no vetor final.

O carregamento do cache de pipelines valida a identidade e o checksum em blocos de 256 KiB, sem preencher previamente todo o destino com zeros. Para caches NRI importados de pelo menos 64 MiB em UMA, a persistência periódica exige 16 novos pipelines e 60 segundos. O fechamento normal mantém a gravação final. Uma interrupção abrupta pode perder compilações recentes.

## Como verificar

- Na raiz, execute `VULKAN_INCLUDE=/caminho/para/Vulkan-Headers/include scripts/hnr/check-uma.sh` com GCC e C++20. Para Android, configure `ANDROID_NDK_HOME` e execute `scripts/hnr/check-uma.sh --android` com um único aparelho conectado. Os testes usam dados sintéticos.
- O início do renderer registra `TRIAEVUM_UMA`. Com o diagnóstico de renderização ou `TRIAEVUM_GPU_MEMORY_TRACE=1`, uma amostra a cada 600 quadros indica capacidade ativa das arenas, bytes de uploads compartilhados, reutilizações ASTC e liberações acumuladas. Os contadores de bytes evitados e liberados são cumulativos, não memória livre.
- Para comparação, defina `TRIAEVUM_MOBILE_UMA=0` antes da inicialização e reinicie o processo. Isso desliga as decisões condicionadas à UMA, incluindo o compartilhamento de geometria entre slots. As otimizações gerais de conversão, uniformes e cache continuam ativas. Para comparar todas as mudanças, use a revisão anterior `af61361`.
- Compare a mesma cena, resolução, estado de cache e modo de interpolação. Registre PSS, RSS, tempo de GPU, P95, P99, crescimento das arenas e fidelidade gráfica durante troca de mapa, restauração, mudanças de materiais e carregamento de texturas. Confira Mali, Adreno e Xclipse separadamente.
