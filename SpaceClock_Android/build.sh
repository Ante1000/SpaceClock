#!/bin/bash
# Builds and signs SpaceClock.apk without Gradle: aapt2 -> javac -> d8 -> zip -> zipalign -> apksigner
# Needs: a JDK (11+), the Android SDK with platform android-34 and build-tools 34.0.0, and the `zip` tool.
#   ANDROID_SDK   path of the SDK (default: $HOME/Android/Sdk)
# Output: build/SpaceClock.apk, signed with a debug key that is generated on the first run (build/debug.keystore).
set -e
cd "$(dirname "$0")"
SDK=${ANDROID_SDK:-$HOME/Android/Sdk}
BT=$SDK/build-tools/34.0.0; AJ=$SDK/platforms/android-34/android.jar
KS=build/debug.keystore
mkdir -p build
[ -f $KS ] || keytool -genkeypair -keystore $KS -alias debug -storepass android -keypass android -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=SpaceClock debug"
rm -rf build/cls build/classes.dex build/base.apk build/aligned.apk build/SpaceClock.apk && mkdir -p build/cls
$BT/aapt2 link -o build/base.apk --manifest AndroidManifest.xml -I $AJ -A assets --min-sdk-version 21 --target-sdk-version 34
javac -nowarn --release 8 -cp $AJ -d build/cls src/app/spaceclock/*.java
$BT/d8 --release --min-api 21 --lib $AJ --output build $(find build/cls -name '*.class')
(cd build && zip -q -u base.apk classes.dex && $BT/zipalign -f -p 4 base.apk aligned.apk && \
 $BT/apksigner sign --ks debug.keystore --ks-key-alias debug --ks-pass pass:android --key-pass pass:android --out SpaceClock.apk aligned.apk)
$BT/apksigner verify build/SpaceClock.apk && ls -la build/SpaceClock.apk
