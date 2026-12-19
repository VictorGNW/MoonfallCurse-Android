# ARM Mali — considerações

- GPUs Mali tipicamente usam renderização tile-based: investigar load/store de attachments, overdraw e bandwidth, sem pressupor ganho.
- Comparar precisão de shaders, registradores, formatos e layout de render passes.
- Evitar sincronizações, blits e resolve redundantes.
- Medir SGSR EdgeDir: implementação de referência Adreno não é garantia de desempenho Mali.
- Preservar caminhos rápidos em Adreno/Xclipse e não impor limites globais pela Mali-G615 MC2.
- Contadores GPU com Arm Performance Studio, quando disponíveis.

## Adaptações do MaliPeanutGPT para o PICA

A referência é o [MaliPeanutGPT CP3, revisão 9e2840f3](https://github.com/Elphari97/MaliPeanutGPT/blob/9e2840f391d0bc3db26d04b95bfab159b35a8fb6/dm/gfx/vk_android/vka_draw.c). As rotinas foram escritas para as interfaces do Moonfall. A seleção depende do caminho NRI ativo e dos recursos de cada operação. O driver escolhido pelo usuário continua valendo.

| Ideia | Uso no Moonfall | Limite |
| --- | --- | --- |
| Cache durante a gravação | Dois conjuntos imutáveis no NRI. Uma sequência A/B/A pode religar A sem outra atualização dos 31 descritores. | Exige continuidade do pipeline, pool, comando, quadro e passe de geometria nativa. Mudanças no recurso de armazenamento ou na costura também invalidam a igualdade. |
| Agrupar barreiras | No upload de uma imagem nova, a cadeia inteira muda para escrita de transferência, recebe regiões disjuntas e volta para leitura. Uma publicação de memória cobre o lote. | Exige todos os níveis declarados e espaço em um buffer já disponível. Atualizações de linhas e cadeias sem espaço mantêm o caminho por nível. |
| Medir quebras de passe | A cada 240 quadros, `TRIAEVUM_PICA_PASS` registra fechamentos e reaberturas por motivo. | Uma reabertura exige o mesmo alvo lógico e perfil de anexos no mesmo quadro. A contagem não comprova que a dependência é dispensável. |

Para comparar, defina no ambiente do host `TRIAEVUM_NRI_SET_REBIND=0` ou `TRIAEVUM_NRI_MIP_BATCH=0`, uma opção por execução. Com ambas ausentes os dois caminhos ficam disponíveis. Use `python3 scripts/hnr/frame_report.py native-stderr.log` em sessões equivalentes. Compare os tempos por quadro e o número de desenhos com `descriptor_sets_rebound` (subconjunto de `descriptor_sets_saved`), `nri_mip_batches` e `nri_barriers_saved` (diferença teórica de chamadas em relação ao envio por nível). O relatório soma janelas completas. Uma execução curta pode terminar antes da primeira amostra.

### Pendências que dependem de evidência

A gravação PICA e o gerenciador de memória NVN usam modelos diferentes. A cópia de páginas modificadas da memória convidada, o alias de BCn por endereço, a emulação de ClipDistance e a troca de atômicas R32UI por SSBO exigem um caso equivalente no PICA. Não houve reprodução de um defeito que justifique essas alterações. Os caminhos de captura compartilhada e transcodificação BCn existentes continuam ativos nos casos compatíveis.

Antes de adiar barreiras globais entre passes, identifique os maiores valores de `pica_upload_reopens`, `pica_copy_reopens` e `pica_attachment_reopens`. Verifique leituras e escritas de cor, profundidade, sombras e compute por sub-recurso. Mantenha a sincronização quando houver dependência. Os testes de host cobrem igualdade dos descritores, mudança de escopo, alinhamento, limites, mipmaps ímpares e contabilidade. Os efeitos sobre tempo de GPU e consumo exigem medição no aparelho.
