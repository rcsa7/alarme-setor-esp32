# App Android - Alarme Setor

Projeto Android nativo para abrir o painel web do ESP32 em um WebView com configuracao de IP e credenciais salvas no aparelho.

## Requisitos

- Android Studio instalado
- Android SDK com API 35
- JDK embutido do Android Studio

## Como gerar APK

1. Abra a pasta `android-app` no Android Studio.
2. Aguarde a sincronizacao do Gradle.
3. Gere o APK de debug com `Build > Build APK(s)`.
4. O arquivo sera criado em `app/build/outputs/apk/debug/app-debug.apk`.

## APK release

- O projeto agora suporta assinatura por `keystore.properties`.
- APK release esperado em `app/build/outputs/apk/release/app-release.apk`.
- Para este workspace foi gerado um keystore local ignorado pelo Git, adequado para instalacao manual.

## Uso

1. Instale o APK no celular Android.
2. Conecte o celular na mesma rede do ESP32, ou no AP `Alarme_Setor_ESP32`.
3. Na primeira abertura, informe o IP do ESP32 ou use o atalho para `http://192.168.4.1`.
4. Informe usuario e senha do painel.