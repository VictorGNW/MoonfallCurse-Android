# Como escolher a build Android

| Objetivo | Procedimento | Evidência esperada |
|---|---|---|
| Revisar documentação | Conferir links e comparar o diff | Apenas Markdown alterado |
| Verificar lógica de CPU do renderizador híbrido | [Teste local do HNR](renderer/HNR.md#reprodução) | Resultado dos testes com e sem diagnóstico |
| Investigar inicialização Vulkan | [Probe de apresentação](../ports/android/MM3D.md#standalone-vulkan-diagnostic) | Log de criação e apresentação, sem ROM |
| Gerar APK com insumos privados | [Actions](ANDROID_ACTIONS_BUILD.md) ou [receita Linux](../ports/android/MM3D.md#prepare-the-publisher-build) | SHA do código, variante, hash, assinatura e logs |
| Preparar uma atualização | [Auditoria da distribuição](TRIAEVUM_ANDROID_RELEASE.md) | Pacote, certificado, versão e assinatura do Forge conferidos |

O aplicativo de distribuição usa `mc`, `org.triaevum.moonfallcurse` e `arm64-v8a`. A variante `dev` tem outro identificador. Em caso de falha de atualização, confira o motivo antes de remover qualquer instalação. Preserve os saves.

Prefira testes específicos e compilação incremental. Registre o que foi executado e quais verificações dependem de hardware. Não execute gameplay autônomo sem solicitação.
