# APK de teste pelo GitHub Actions

O [workflow de APK](../.github/workflows/android-apk-artifact.yml) gera um artefato por execução. A publicação de uma Release é uma etapa separada.

## APK de teste independente

O [workflow de teste](https://github.com/VictorGNW/MoonfallCurse-Android/actions/workflows/android-test-apk.yml) usa o código da revisão selecionada, o runtime ARM64 em Release e o aplicativo `mcDebug`. O identificador `org.triaevum.moonfallcurse.test` permite instalar o teste ao lado do aplicativo oficial. O Android mantém os dados e os saves separados. A primeira execução exige preparar o próprio dump compatível no Forge.

O APK usa a assinatura de depuração do SDK. O certificado de teste pode mudar entre execuções. Preserve os dados de teste antes de substituir uma instalação com certificado diferente. O teste não usa as chaves do publisher e não deve ser distribuído como atualização. O artefato `Moonfall-Test-<número>-arm64` inclui o APK verificado pelo `apksigner`, certificado público, SHA-256 e identificação da revisão. O Actions retém o ZIP por sete dias.

### Teste com o renderizador PanVK recompilado

Para incluir as [otimizações internas do PanVK](renderer/PANVK.md), abra **Run workflow** no fluxo de teste, selecione a branch `panvk-compat-performance` e marque apenas `registry_provider`. Procure o artefato `Moonfall-PanVK-Renderer-<número>-arm64`. Em `BUILD_INFO.txt`, confira se `runtime_and_renderer_commit` corresponde a `source_commit`.

O fluxo compila o runtime, o renderizador Vulkan/NRI, o carregador, o módulo do título, o Forge e o aplicativo. O módulo do título vem das fontes verificadas do catálogo desktop. O registro A32 vem da biblioteca ARM64 já compilada do APK oficial 0.5.2. O fluxo confere o certificado e o SHA-256 do APK, a assinatura e o inventário do Forge original, os seis símbolos necessários e o SHA-256 da biblioteca. A cópia extra, `libmm3d_registry_052.so`, aumenta o tamanho da instalação. A versão de teste utiliza o inventário do Forge gerado para o novo runtime e a assinatura de depuração do APK.

Na inicialização, o runtime abre essa biblioteca por caminho absoluto, em escopo local. O código de compatibilidade verifica cada ponto de entrada e sua continuação e todos os locais obrigatórios de iluminação. Uma falha interrompe a inicialização. Confira a mensagem `MM3D A32 0.5.2: verified` no arquivo `data/logs/native-stderr.log` da instalação de teste. O funcionamento no aparelho depende do carregador do Android e da compatibilidade binária da versão 0.5.2. A opção fica restrita aos testes ARM64 isolados. Para a compilação de publicação, mantenha o registro em código-fonte.

### Teste do carregador PanVK com o runtime da versão 0.5.2

Na execução manual do workflow de teste, marque `prebuilt_runtime` para gerar `Moonfall-PanVK-Loader-0.5.2-<número>-arm64`. O Gradle compila a interface da revisão escolhida e o NDK compila o carregador Vulkan. O APK usa o mesmo identificador `.test` descrito acima. Essa opção dispensa o ZIP A32 porque reutiliza o runtime, o renderizador e o módulo do título da [versão 0.5.2](https://github.com/VictorGNW/MoonfallCurse-Android/releases/tag/v0.5.2). As alterações internas de renderização da branch só entram na compilação completa.

O processo verifica o SHA-256 e o certificado do APK de origem, a assinatura do Forge, as revisões do runtime e do título e os símbolos exportados pelo carregador. O teste mantém a verificação do Forge no aparelho. Confira a origem de cada componente em `BUILD_INFO.txt`.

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

### Assinatura permanente (APK)

Reutilizar os **Secrets** já usados em [android-signing-check.yml](../.github/workflows/android-signing-check.yml):
`TRIAEVUM_ANDROID_KEYSTORE_B64`, `TRIAEVUM_ANDROID_KEYSTORE_PASS`, `TRIAEVUM_ANDROID_KEY_ALIAS`, `TRIAEVUM_ANDROID_KEY_PASS`,. O workflow do APK lê a [impressão digital pública](../ports/android/signing/mm3d-apk-cert.sha256) e recusa uma variável `TRIAEVUM_ANDROID_SIGNER_SHA256` divergente. O verificador manual de assinatura também utiliza essa variável.

O pacote Forge exige **outra chave**, Ed25519, cuja chave pública já seja confiável ao Forge distribuído. Para o workflow, fornecer `TRIAEVUM_RELEASE_SIGNING_KEY_B64` em Secret; **não gerar uma chave nova** para contornar falhas de assinatura. A etapa de compilação também lê `TRIAEVUM_RELEASE_SIGNING_PASSPHRASE` para PEM criptografado. Confirme esse suporte no YAML selecionado. Um APK assinado não basta quando o Forge package está sem assinatura válida.

A opção `unsigned_candidate` é apenas para inspeção técnica: não produz APK atualizável sobre a instalação assinada.
