# APK de teste pelo GitHub Actions

O [workflow de APK](../.github/workflows/android-apk-artifact.yml) gera um artefato por execução. A publicação de uma Release é uma etapa separada.

## Escolha a revisão antes de compilar

1. Abra [Actions → Moonfall Curse Android APK](https://github.com/VictorGNW/MoonfallCurse-Android/actions/workflows/android-apk-artifact.yml) e selecione **Run workflow**.
2. Selecione a branch que contém o workflow. Em `source_ref`, informe o SHA completo do código que deseja compilar. Confira se os insumos correspondem a ele.
3. Para uma atualização assinada, mantenha `unsigned_candidate` desmarcado. Confira a etapa de pré-requisitos. Se faltar uma entrada, o job de compilação pode ser pulado mesmo quando a execução aparece verde.
4. Baixe `Moonfall-Curse-Android-<número>-arm64` em **Artifacts**. Confira `source_commit`, `source_ref` e `signed` em `BUILD_INFO.txt`, o hash em `SHA256SUMS.txt` e o certificado do APK antes de instalar. A retenção configurada é de sete dias.

**Por que informar o SHA?** Na principal em `3654d34`, o valor padrão é `33869421a64ac7b2b3070fb7e1383a6071addd4f`. Essa revisão antecede o trabalho multicore de `594413b`. O filtro de push ainda aponta para a branch de build removida. Use a execução manual. Na revisão de integração `43bf8fe`, o padrão é a tag `v0.5.0-alpha.2`.

## Insumos do publisher

A árvore pública depende dos arquivos privados de compilação. O [guia local](../ports/android/MM3D.md) explica a relação entre o código traduzido, o registro A32 e a referência desktop. Mantenha ROMs, chaves, saves e insumos privados fora dos artefatos.

Disponibilizar **fora do repositório** um ZIP do publisher acessível por URL HTTPS restrita; configurar `MM3D_PUBLISHER_BUNDLE_URL` como **GitHub Actions Secret**. Para autenticação por bearer token, configurar opcionalmente `MM3D_PUBLISHER_BUNDLE_TOKEN`. Pode-se configurar `MM3D_PUBLISHER_BUNDLE_SHA256` em **Actions Variables** para validar o download.

O ZIP deve conter somente três diretórios na raiz:

```text
translated-sources/  # traduzido do build correspondente do título
a32-registry/       # a32_generated_overlay_r18 correspondente
desktop-reference/  # pacote de release desktop correto, com manifesto e fontes exigidos
```

A distribuição de material de jogo protegido deve respeitar os direitos aplicáveis. Não armazenar ROMs nem credenciais nesse ZIP. Se os diretórios estiverem ausentes, o build termina antes de qualquer APK ser publicado.

### Assinatura permanente (APK)

Reutilizar os **Secrets** já usados em [android-signing-check.yml](../.github/workflows/android-signing-check.yml):
`TRIAEVUM_ANDROID_KEYSTORE_B64`, `TRIAEVUM_ANDROID_KEYSTORE_PASS`, `TRIAEVUM_ANDROID_KEY_ALIAS`, `TRIAEVUM_ANDROID_KEY_PASS`, e **Variable** `TRIAEVUM_ANDROID_SIGNER_SHA256`.

O pacote Forge exige **outra chave**, Ed25519, cuja chave pública já seja confiável ao Forge distribuído. Para o workflow, fornecer `TRIAEVUM_RELEASE_SIGNING_KEY_B64` em Secret; **não gerar uma chave nova** para contornar falhas de assinatura. A revisão `43bf8fe` também lê `TRIAEVUM_RELEASE_SIGNING_PASSPHRASE` para PEM criptografado. Confirme esse suporte no YAML selecionado. Um APK assinado não basta quando o Forge package está sem assinatura válida.

A opção `unsigned_candidate` é apenas para inspeção técnica: não produz APK atualizável sobre a instalação assinada.
