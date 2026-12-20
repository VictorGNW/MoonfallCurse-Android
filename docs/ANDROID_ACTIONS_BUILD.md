# APK de teste pelo GitHub Actions

O [workflow de APK](../.github/workflows/android-apk-artifact.yml) gera um artefato por execução. A publicação de uma Release é uma etapa separada.

## APK de teste independente

O [workflow de teste](https://github.com/VictorGNW/MoonfallCurse-Android/actions/workflows/android-test-apk.yml) usa o código da revisão selecionada, o runtime ARM64 em Release e o aplicativo `mcDebug`. O identificador `org.triaevum.moonfallcurse.test` permite instalar o teste ao lado do aplicativo oficial. O Android mantém os dados e os saves separados. A primeira execução exige preparar o próprio dump compatível no Forge.

O APK usa a assinatura de depuração do SDK. O certificado de teste pode mudar entre execuções. Preserve os dados de teste antes de substituir uma instalação com certificado diferente. O teste não usa as chaves do publisher e não deve ser distribuído como atualização. O artefato `Moonfall-Test-<número>-arm64` inclui o APK verificado pelo `apksigner`, certificado público, SHA-256 e identificação da revisão. O Actions retém o ZIP por sete dias.

### Teste com o renderizador PanVK recompilado

Para compilar o renderizador com o registro A32 r18 de fontes verificadas, abra **Run workflow** no fluxo de teste, selecione a branch `panvk-compat-performance` e mantenha `registry_provider`, `prebuilt_runtime` e `launcher_update` desmarcados. Sem um bundle configurado, o Actions baixa e valida por SHA-256 o registro r18 publicado, depois recompila runtime, título, Forge e renderizador a partir do código-fonte. Procure o artefato `Moonfall-Test-<número>-arm64`. Em `BUILD_INFO.txt`, confira `source_commit` e `runtime_and_renderer_commit`.

Esse APK de teste usa assinatura debug e não consulta as chaves privadas do publisher nem a chave Ed25519 do pacote Forge. O workflow verifica o inventário Forge junto com os binários ARM64 antes de publicar o artefato. `registry_provider` é outro modo de teste: ele substitui o A32 de fontes pela biblioteca de compatibilidade extraída e verificada do APK 0.5.2, portanto não gera nem recompila o r18.

Para usar o modo `registry_provider`, marque essa opção e deixe as outras desmarcadas. Ele compila o runtime, renderizador Vulkan/NRI, carregador, título e Forge, mas usa a API A32 compilada do APK oficial 0.5.2. O workflow confere o certificado e o SHA-256 do APK, a assinatura e o inventário Forge original, os seis símbolos necessários e o hash da biblioteca. A cópia extra `libmm3d_registry_052.so` aumenta a instalação. Esse caminho testa as otimizações PanVK com o provedor anterior e não gera nem recompila o r18.

Na inicialização, o runtime abre essa biblioteca por caminho absoluto, em escopo local. O código de compatibilidade verifica cada ponto de entrada e sua continuação e todos os locais obrigatórios de iluminação. Uma falha interrompe a inicialização. Confira a mensagem `MM3D A32 0.5.2: verified` no arquivo `data/logs/native-stderr.log` da instalação de teste. O funcionamento no aparelho depende do carregador do Android e da compatibilidade binária da versão 0.5.2. A opção fica restrita aos testes ARM64 isolados. Para a compilação de publicação, mantenha o registro em código-fonte.

### Teste do carregador PanVK com o runtime da versão 0.5.2

Na execução manual do workflow de teste, marque `prebuilt_runtime` para gerar `Moonfall-PanVK-Loader-0.5.2-<número>-arm64`. O Gradle compila a interface da revisão escolhida e o NDK compila o carregador Vulkan. O APK usa o mesmo identificador `.test` descrito acima. Essa opção dispensa o ZIP A32 porque reutiliza o runtime, o renderizador e o módulo do título da [versão 0.5.2](https://github.com/VictorGNW/MoonfallCurse-Android/releases/tag/v0.5.2). As alterações internas de renderização da branch só entram na compilação completa.

O processo verifica o SHA-256 e o certificado do APK de origem, a assinatura do Forge, as revisões do runtime e do título e os símbolos exportados pelo carregador. O teste mantém a verificação do Forge no aparelho. Confira a origem de cada componente em `BUILD_INFO.txt`.

### Atualizar o menu de driver sobre o renderizador já compilado

Para uma correção pequena da interface de driver sem recompilar os módulos A32, abra **Run workflow**, marque apenas `launcher_update` e deixe `base_renderer_run` no valor padrão `50613986803` (execução verificada que gerou o renderizador PanVK atual). O workflow confere o APK-base, recompila o menu e o carregador Vulkan, preserva o renderizador e o título, e verifica novamente o inventário Forge. Procure `Moonfall-PanVK-Renderer-Menu-Fix-<número>-arm64`; o APK é de teste com assinatura debug e não exige chaves privadas.

## Atualização assinada

1. Abra [Actions → Moonfall Curse Android APK](https://github.com/VictorGNW/MoonfallCurse-Android/actions/workflows/android-apk-artifact.yml) e selecione **Run workflow**.
2. Selecione a branch que contém o workflow. Deixe `source_ref` vazio para usar o commit do evento ou informe um SHA completo para fixar outra revisão. Confira se os insumos correspondem a ele.
3. Para uma atualização assinada, mantenha `unsigned_candidate` desmarcado. Confira a etapa de pré-requisitos. Se faltar uma entrada, a verificação falha e lista apenas os nomes das configurações ausentes.
4. Baixe `Moonfall-Curse-Android-<número>-arm64` em **Artifacts**. Confira `source_commit`, `source_ref` e `signed` em `BUILD_INFO.txt`, o hash em `SHA256SUMS.txt` e o certificado do APK antes de instalar. A retenção configurada é de sete dias.

O workflow usa `github.sha` por padrão. A execução automática acompanha alterações no próprio YAML na principal ou em `build/apk-*`. Para alterações apenas de código, use a execução manual. A compilação de componentes nativos tem workflow separado e não gera APK.

## Insumos do publisher

O endereço da antiga beta Android passou a retornar HTTP 404. O [verificador](../tools/android/mm3d_test_inputs.py) usa a [referência desktop](https://github.com/coccofresco/TriAevum/releases/tag/moonfall-curse-v0.5.0-alpha.1) fixada por SHA-256. As fontes traduzidas vêm do catálogo dessa referência. O verificador confere o hash de cada arquivo e exige a mesma identidade de tradução para todas as revisões. O registro A32 é uma entrada separada. Se o ZIP A32 antigo estiver indisponível, procura uma cópia com o mesmo SHA-256 nas releases do projeto e do TriAevum. A preparação confere o catálogo e o inventário, e o CMake verifica os pontos de entrada exigidos pelo runtime. Um registro vazio impede a geração do APK.

Para restaurar o build público, o ZIP original `Moonfall-Curse-Android-a32-source.zip` pode ser anexado a uma release do projeto. O digest esperado é `73191c3e5364d51ed3e56b07af8e3122859e1aa7c5602239c7a43f7d1f56a3a8`. Não inclua ROM, chaves ou arquivos pessoais.

Para preparar as entradas localmente com uma cópia do ZIP original, execute na raiz do projeto com uma pasta de saída nova.

```sh
python3 -m tools.android.mm3d_test_inputs build/mm3d-inputs --registry-zip /caminho/Moonfall-Curse-Android-a32-source.zip
```

O SHA-256 é verificado antes da extração. Para usar uma pasta já descompactada, siga o guia local e passe o diretório do registro a `--a32-registry`. O workflow isolado continua independente das credenciais do publisher.

O ZIP privado tem preferência quando configurado e continua necessário para revisões anteriores sem o verificador. O [guia local](../ports/android/MM3D.md) explica a relação entre o código traduzido, o registro A32 e a referência desktop. Mantenha ROMs, chaves, saves e insumos privados fora dos artefatos.

Para usar um ZIP privado, mantenha-o fora do repositório e configure a URL HTTPS restrita no secret `MM3D_PUBLISHER_BUNDLE_URL`. Para autenticação por bearer token, configurar opcionalmente `MM3D_PUBLISHER_BUNDLE_TOKEN`. Pode-se configurar `MM3D_PUBLISHER_BUNDLE_SHA256` em **Actions Variables** para validar o download.

O ZIP deve conter somente três diretórios na raiz:

```text
translated-sources/  # traduzido do build correspondente do título
a32-registry/       # a32_generated_overlay_r18 correspondente
desktop-reference/  # pacote de release desktop correto, com manifesto e fontes exigidos
```

A distribuição de material de jogo protegido deve respeitar os direitos aplicáveis. Não armazenar ROMs nem credenciais nesse ZIP. Se os diretórios estiverem ausentes, o build termina antes de qualquer APK ser publicado.

Para gerar de novo o A32 r18 com título próprio, siga a seção [Pipeline](MOONFALL_CURSE.md#pipeline-reproducible-outside-the-repository): extraia ExHeader, `code.bin` e RomFS da sua cópia, monte o manifesto e inventário de funções, combine os limites de patch com as entradas suplementares e rode `generate_aot.py`. A geração precisa desses dados específicos do título, mas não precisa de chave de assinatura. Depois passe as três pastas ao comando local abaixo. `a32-registry` deve conter o diretório gerado `a32_generated_overlay_r18` e os arquivos de registro exigidos pelo runtime.

```sh
args=(python3 -I tools/android/android_release.py --title mm3d --isolated-test \
  --work /tmp/mm3d-test --ndk "$ANDROID_NDK_HOME" \
  --source-commit "$(git rev-parse HEAD)" \
  --a32-registry /caminho/a32_generated_overlay_r18 \
  --translated-sources /caminho/translated-sources \
  --reference-package /caminho/desktop-reference)
"${args[@]}" --check
"${args[@]}" --run
```

O APK resultante usa assinatura debug e passa pela validação Forge de teste. Para deixar o Actions usar esse r18 recém-gerado, publique um ZIP contendo `translated-sources/`, `a32-registry/` e `desktop-reference/` num endpoint HTTPS acessível ao workflow. Configure `MM3D_PUBLISHER_BUNDLE_URL`; `MM3D_PUBLISHER_BUNDLE_TOKEN` e `MM3D_PUBLISHER_BUNDLE_SHA256` são opcionais conforme o endpoint e a política local. Essas variáveis só entregam os insumos e não são chaves de assinatura.

### Assinatura permanente (APK)

Reutilizar os **Secrets** já usados em [android-signing-check.yml](../.github/workflows/android-signing-check.yml):
`TRIAEVUM_ANDROID_KEYSTORE_B64`, `TRIAEVUM_ANDROID_KEYSTORE_PASS`, `TRIAEVUM_ANDROID_KEY_ALIAS`, `TRIAEVUM_ANDROID_KEY_PASS`,. O workflow do APK lê a [impressão digital pública](../ports/android/signing/mm3d-apk-cert.sha256) e recusa uma variável `TRIAEVUM_ANDROID_SIGNER_SHA256` divergente. O verificador manual de assinatura também utiliza essa variável.

O pacote Forge exige **outra chave**, Ed25519, cuja chave pública já seja confiável ao Forge distribuído. Para o workflow, fornecer `TRIAEVUM_RELEASE_SIGNING_KEY_B64` em Secret; **não gerar uma chave nova** para contornar falhas de assinatura. A etapa de compilação também lê `TRIAEVUM_RELEASE_SIGNING_PASSPHRASE` para PEM criptografado. Confirme esse suporte no YAML selecionado. Um APK assinado não basta quando o Forge package está sem assinatura válida.

A opção `unsigned_candidate` é apenas para inspeção técnica: não produz APK atualizável sobre a instalação assinada.
