# بناء دانة · Building DanaOS

[العربية](#ar) · [English](#en) · [README](../README.md) · [Status](../STATUS.md)

<a id="ar"></a>

## بالعربية

استخدم جهازًا افتراضيًا منفصلًا بنظام **دبيان 13، معمارية amd64**. أوامر تثبيت الأدوات أدناه مخصّصة له فقط. نفّذ البناء والاختبارات بحساب عادي. تنتج هذه الخطوات تطبيقات وحزمًا محلية داخل مجلد المشروع.

1. ثبّت [أدوات التطوير](#packages) داخل الجهاز الافتراضي.
2. اتبع [خطوات تجهيز المشروع](#source). يتحقق `tools/prepare-sdk` من بصمة حزمتين محددتين ثم يستخرج ثلاثة ملفات تشغيل يستخدمها المشغّل. يحتفظ بها في `recovery/packages` دون تثبيتها في النظام. إذا سبق تنزيل الحزم، استخدم `tools/prepare-sdk --from-dir /path/to/pool/main` بدل أمر التنزيل.
3. لتشغيل اختبارات السحابة، نفّذ [خطوة rclone](#cloud) في نفس الطرفية. تعتمد الاختبارات على ملفات مؤقتة، ولا تحتاج حسابًا شخصيًا. قد يتخطى الاختبار هذه الحالات عند غياب الدعم المطلوب.
4. نفّذ [البناء والاختبار والتحزيم](#build). تكون الحزم التسع في `artifacts/debs`. رقم الحزم المحلية الافتراضي `1.0.0~rebuild1`، ورقم حزم قناة التحديث الموقّعة `1.0.0~rebuild11`.

ملفات التشغيل الثلاثة هي نسخة توافق من `libDanaKit.so.1` وملفا `dana-agent` و`dana-share`. مصدر مكتبة الواجهة الحالية موجود في [kit](../kit/). إعداد وسيط إقلاع منفصل يحتاج إلى متطلبات إضافية تشمل بيانات الترجمة وحزمة المزامنة. لا توجد صورة تثبيت منشورة.

<a id="en"></a>

## English

Use a disposable **Debian 13 amd64 virtual machine**. Install dependencies inside that VM only. Run the build and tests as a regular user. These steps produce applications and local packages inside the checkout.

1. Install the [development packages](#packages) in the VM.
2. [Get the source](#source). The helper checks the SHA-256 hashes of two pinned packages and the three launcher runtime files it extracts under `recovery/packages`. It makes no system installation. To use an existing archive, substitute `tools/prepare-sdk --from-dir /path/to/pool/main` for the download step.
3. For cloud tests, follow the [rclone step](#cloud) in the same shell. These tests run against temporary fixtures without personal credentials. Cases may be skipped if the required backend is missing.
4. [Build, test and package](#build). The nine packages appear under `artifacts/debs`. Local packages default to `1.0.0~rebuild1`. The signed update channel provides `1.0.0~rebuild11`.

The three binary dependencies are the launcher's compatibility copy of `libDanaKit.so.1`, `dana-agent` and `dana-share`. The current UI library lives in [kit](../kit/). Creating boot media is a separate workflow requiring additional assets including translation data and the cloud package. The installation ISO is unpublished.

<a id="packages"></a>

### أدوات التطوير · Development packages

```sh
sudo apt-get update
sudo apt-get install --no-install-recommends \
  build-essential cmake ninja-build pkg-config git ca-certificates curl \
  qt6-base-dev qt6-qpa-plugins liblayershellqtinterface-dev libjsoncpp-dev \
  wayfire-dev libpango1.0-dev libcairo2-dev libgles-dev libegl-dev libglm-dev \
  libinput-dev libevdev-dev libglib2.0-dev libwayland-dev python3 poppler-utils \
  libarchive-tools librsvg2-common binutils dpkg-dev fonts-noto-core fonts-inter \
  dbus-daemon libglib2.0-bin gsettings-desktop-schemas dconf-cli
```

<a id="source"></a>

### تجهيز المشروع · Get the source

```sh
git clone https://github.com/aalsabi/DanaOS.git
cd DanaOS
tools/prepare-sdk
tools/prepare-sdk --check
sha256sum --quiet -c recovery/SHA256SUMS
```

<a id="cloud"></a>

### اختبارات المزامنة · Cloud test fixtures

```sh
tools/cloud-package --fetch
dpkg-deb -x artifacts/cloud/rclone-v1.76.1-linux-amd64.deb .work/cloud
export PATH="$PWD/.work/cloud/usr/bin:$PATH"
```

<a id="build"></a>

### البناء والاختبار والتحزيم · Build, test and package

```sh
tools/build
ctest --test-dir build/release --output-on-failure
tools/package
(cd artifacts/debs && sha256sum -c SHA256SUMS)
```

[بيئة الاختبار · Tested toolchain](build-environment.md) · [المصادر والحقوق · Credits](credits.md)
