# Pipeline cache

- Distinguir cache de driver, cache de shaders, artefatos PICA e pipeline NRI.
- Definir identidade de compatibilidade por GPU/driver, renderer, versão de shader e configurações relevantes.
- Persistir de modo atômico e com limites de tamanho; não aceitar dados corruptos.
- Evitar flush excessivo ou serialização bloqueante durante frames.
- Medir misses a frio/quente e custos de preparação.
- Não afirmar benefício sem resultados; manter fallback após invalidação.

## Diagnóstico Android e Forge na branch experimental

Use duas execuções da mesma versão, perfil, driver, preset e cena. Guarde o `native-stderr.log` de cada uma antes de reiniciar. Preserve o cache entre elas. A [ferramenta de comparação](../../tools/android/shader_cache_report.py) funciona sem SDK.

```sh
python3 tools/android/shader_cache_report.py primeira.log segunda.log
```

| Registro | Interpretação |
|---|---|
| `TRIAEVUM_FRAGMENT_ARTIFACT_MISS` ou `TRIAEVUM_PASS_ARTIFACT_MISS` | Ausência no catálogo embutido. Ainda pode haver um binário no pacote ou no disco. |
| `TRIAEVUM_SPIRV_CACHE_CONFIG` | Diretório, identidade do compilador e disponibilidade do cache. O identificador resumido do contrato serve para comparar sessões. A chave em disco continua usando o contrato completo. |
| `TRIAEVUM_SPIRV_COMPILED` | Compilação efetiva concluída no caminho Vulkan de compatibilidade/PICA. Amostragem das oito primeiras e potências de dois. Omissão de uma amostra não demonstra reutilização. |
| `TRIAEVUM_SPIRV_CACHE`, `TRIAEVUM_PASS_SHADER_CACHE` e `TRIAEVUM_SHADERC_AUDIT` | Totais no encerramento. Conferir compilações, rejeições, erros de escrita e tempo. Encerramento forçado pode impedir o resumo. |
| `TRIAEVUM_SHADER_REUSE` | Pedidos simultâneos agrupados por instância, estágio e fonte completa. São contabilizados separadamente dos hits em disco. Pedidos diferentes continuam paralelos. |
| `TRIAEVUM_NRI_CACHE_LOAD` | `loaded` indica validação do arquivo. `accepted_bytes` informa o tamanho fornecido na inicialização bem-sucedida. Não garante cobertura de cada pipeline. |
| `TRIAEVUM_NRI_PIPELINE_CACHE_STORE` | Resultado da gravação final. Snapshot indisponível ou maior que 512 MiB conserva o último arquivo. Os pipelines novos podem continuar ausentes na sessão seguinte. |

Se o contrato mudar, conferir a compilação do APK. O Android pode mapear bibliotecas diretamente do APK, e a identificação do compilador nesse caso inclui o contêiner. Não reutilizar entradas incompatíveis. Se o contrato se mantiver, comparar `repeated_compile_samples`, erros de gravação, hits e rejeições. Mesmo com zero chamadas ao Shaderc, o driver pode gastar tempo criando pipelines. Correlacionar com [tempos de frame](FRAME_TIME_TRIAGE.md) antes de atribuir os travamentos a uma causa.

### Alterações e validação em Linux

- O Forge libera o conteúdo de entrada depois que o driver cria o cache. As capturas periódica e final verificam o limite antes de alocar a cópia. Uma falha temporária da captura periódica permite mais uma tentativa no intervalo seguinte.
- O compilador AOT verifica o pacote temporário antes de substituir o anterior. Pacote, manifesto e relatório de preparação são publicados individualmente de forma atômica. Não há transação conjunta dos três arquivos.
- Os testes com Shaderc real resolveram os 69 módulos fixos pelo catálogo embutido. O teste com fontes sintéticas recompilou zero módulos na segunda execução e um após corromper uma entrada. Uma compilação inválida preservou o pacote e o manifesto anteriores. Variantes de macro distintas mantiveram bytecode separado.
- As verificações locais cobrem arquivos, contratos, concorrência, compilação e análise de logs. Não medem stutter em hardware Android. O limite histórico de 128 MiB visto em um log antigo já era de 512 MiB na base desta alteração.
