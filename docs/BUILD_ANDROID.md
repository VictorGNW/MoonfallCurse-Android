# Como escolher a build Android

Confira os [identificadores e assinaturas](DEVELOPMENT_STATUS.md) antes de instalar. O APK de teste do Actions usa o sufixo `.test`. O Moonfall FG local usa `.test.fg` e tem dados separados.

| Objetivo | Procedimento | Evidência esperada |
|---|---|---|
| Revisar documentação | Conferir links e comparar o diff | Apenas Markdown alterado |
| Verificar lógica de CPU do renderizador híbrido | [Teste local do HNR](renderer/HNR.md#reprodução) | Resultado dos testes com e sem diagnóstico |
| Investigar inicialização Vulkan | [Probe de apresentação](../ports/android/MM3D.md#standalone-vulkan-diagnostic) | Log de criação e apresentação, sem ROM |
| Gerar APK com insumos privados | [Actions](ANDROID_ACTIONS_BUILD.md) ou [receita Linux](../ports/android/MM3D.md#prepare-the-publisher-build) | SHA do código, variante, hash, assinatura e logs |
| Preparar uma atualização | [Auditoria da distribuição](TRIAEVUM_ANDROID_RELEASE.md) | Pacote, certificado, versão e assinatura do Forge conferidos |

O aplicativo de distribuição usa `mc`, `org.triaevum.moonfallcurse` e `arm64-v8a`. A variante `dev` tem outro identificador. Em caso de falha de atualização, confira o motivo antes de remover qualquer instalação. Preserve os saves.

Ao substituir `libTriAevum.so`, atualize os hashes em `recipes/precompiled-titles.json` e `forge-package.json` antes de assinar. Confira a assinatura do Forge e a integridade dos arquivos no APK final.

Após a 0.5.2, `tools/android/android_release.py --run` também verifica o APK montado pelo Gradle nas variantes de teste, candidata e assinada. O processo compara catálogo e inventário com os arquivos preparados, confere a revisão, o tamanho e o SHA-256 de cada entrada e valida as referências do catálogo. A distribuição assinada também exige a assinatura do Forge e o certificado do APK. A validação termina com erro antes de publicar o artefato se os arquivos divergirem.

Prefira testes específicos e compilação incremental. Registre o que foi executado e quais verificações dependem de hardware. Não execute gameplay autônomo sem solicitação.
