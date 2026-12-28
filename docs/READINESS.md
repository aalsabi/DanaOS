# مراجعة جاهزية دانة · Release readiness

[English](#en) · [حالة الإصدار السابق](../STATUS.md)

هذه نتائج دانة `2026.12.28.6` على أجهزة افتراضية منفصلة. [مقتطفات الاختبار وبصمة الصورة](results/28.6.txt) · [حزم التطوير الموقّعة](https://github.com/aalsabi/DanaOS/tree/cac71d879f1693aa7cb7e3fccf47db4704b3d553). الصورة محلية فقط.

## ما الذي نجح عبر الإنترنت؟

1. في تثبيت تجريبي مبني على 28.5 مع مدير التحديثات ومصادر 28.6، كانت نواة Backports ‏`7.3.8` أحدث إصدار متاح. اخترنا خط دبيان المستقر `6.12.117` في هذا المحاكي فقط. بعد إفراغ مخبأ الحزم استدعينا خدمة التحديث التي تستخدمها الواجهة. جلبت نواة الأمان `6.12.122` وثبّتتها، وأثبت إقلاع لمرة واحدة من GRUB أن النواة الجديدة تعمل. بقي الإقلاع الافتراضي على `7.3.8`.
2. حدّثنا حزم دانة التسع من `rebuild1` إلى `rebuild12` عبر GitHub. تحقّق مدير التحديثات من توقيع المستودع وبصمات الحزم.
3. أقلعنا من الصورة الجديدة عبر UEFI، وثبّتناها في تجربة مستقلة على قرص افتراضي فارغ. طابق إصدار المصنع قناة التحديث. تزامنت الساعة مع خادم وقت خارجي في منطقة الرياض. عند تشغيل آلية التحديث التلقائي يدويًا حدّثت Firefox ESR وحزمتي العربية والفرنسية. بعدها أعاد مدير التحديثات قائمة فارغة.
4. تطابق 113 ملفًا داخل الصورة مع الحزم المحلية. فُتحت الإعدادات والملفات ومشغّل التطبيقات في جلستين بالعربية والإنجليزية، واشتغل قارئ الشاشة في كلتيهما.

## ما تغيّر؟

- **تحديث النواة** يراجع مدير التحديثات التبعيات الجديدة ويطبّق الخطة نفسها عند التنزيل والتثبيت مع منع الإزالة. أضيف مصدر النواة المستخدم في صورة العتاد. تشمل السياسة التلقائية تحديثات أمان دبيان فقط، وتتوقف في الجلسة الحية وعند انتظار الاسترداد. تتطلب نواة Backports متابعة مستقلة من شاشة التحديثات.
- **الإصدارات** الرقم في [packaging/version](../packaging/version) هو الحد الأدنى لبناء الحزم. يفحص البناء أسماء الحزم التسع وإصداراتها وبصماتها ويقارنها بالمستودع المحلّي إن توفر. يعرف الاسترداد إصدار المصنع من ملف البصمات في كل جهاز.
- **اللغة والوقت** يتيح المثبّت اختيار المنطقة الزمنية ويفترض الرياض عند اختيار العربية دون تحديد مدينة أخرى. تعرض الإعدادات تغيير المنطقة وتشغيل مزامنة الساعة وإيقافها. يحترم التاريخ المنطقة المختارة صراحة.
- **سطح المكتب** يعرض المتجر أربعة اقتراحات محلية قبل إضافة أي مصدر. تتطلب إضافة Flathub موافقة. أضيفت أدوات الطباعة وقارئ الشاشة. فُعّلت حمايات المترجم في البرامج المعاد بناؤها.
- **التحقق** نجحت المجموعات الآلية الـ25. نجحت محاكاة حل تبعيات الصورة مع 782 حزمة. اختبرنا التثبيت المؤقت للحزم داخل محاكي منفصل أُقلع من صورة 28.5 للقراءة فقط، دون شبكة أو قرص فعلي. استلمت طابعة افتراضية مهمة، وتولّد ملف نطق عربي، وضُبطت الرياض على ‎+03:00، واشتغلت خدمة مزامنة الوقت. نجحت ترقية الحزم التسع إلى `rebuild12` ثم استعادة `rebuild1`.
- **قارئ الشاشة** اشتغل Orca داخل جلسة دانة الرسومية. رأت خدمة الوصول نافذة إعدادات النظام وأربعة عناصر مباشرة بداخلها. يبقى اختبار التصفح الكامل بالنطق ولوحة المفاتيح.
- **هوية دانة** أُعيد رسم ثماني أيقونات أصلية لمجموعة التطبيقات. يخضع كود دانة المملوك للمشروع [لرخصة GPLv3](../LICENSE). احتفظت المكوّنات الخارجية بشروطها.
- **حدود الاختبار** ما زال مفتاح المستودع للتطوير. يبقى اعتماد مفتاح إنتاج واختبار العتاد الحقيقي، خصوصًا الواي فاي والبطارية والسكون والرسوميات والطباعة. لم نختبر ترقية من نواة Backports إلى إصدار أحدث منها أو انتظار المؤقّت اليومي.

<a id="en"></a>

## DanaOS 2026.12.28.6

The local installation image and the [signed development repository](https://github.com/aalsabi/DanaOS/tree/cac71d879f1693aa7cb7e3fccf47db4704b3d553) both use nine `1.0.0~rebuild12` packages. [Selected output and local ISO digest](results/28.6.txt).

- **VM A** used an installation based on 28.5 with the new updater and sources. The latest Backports candidate was already installed. We selected Debian stable 6.12.117 for a controlled test and cleared the package cache. The graphical updater's backend downloaded and installed the 6.12.122 security kernel. A one-time GRUB boot ran that kernel. The next default boot returned to 7.3.8. A signed update from GitHub upgraded all nine DanaOS packages from rebuild1 to rebuild12.
- **VM B** installed 28.6 on a blank virtual disk. The factory version matched the remote archive. The clock synchronized with an external NTP server in the Riyadh time zone. Invoking unattended-upgrade on demand updated Firefox ESR and two language packs, leaving zero pending updates. The daily timer was enabled. Its scheduled execution was not observed.
- **Live media** booted through UEFI to the welcome screen. Media checks matched 113 files to the built packages. Separate Arabic and English sessions opened Settings, Files and Apps and ran Orca. The eight new icons are visible in the [gallery](https://aalsabi.github.io/DanaOS/?lang=en).
- **Earlier checks** covered all 25 automated groups, dependency resolution for 782 packages, recovery from rebuild12 to rebuild1, a virtual print job and Arabic speech synthesis.

Orca ran in a graphical Wayland session. AT-SPI exposed the System Settings window with four direct children. End-to-end spoken navigation still needs human testing.

The original DanaOS code is licensed under [GPLv3 only](../LICENSE). Third-party terms are documented in [credits](credits.md). Signing still uses a development key. Physical hardware and an upgrade between Backports kernel versions remain untested. Automatic Debian security updates exclude Backports and DanaOS packages. Review those channels separately.

### Verification

Follow the [build guide](BUILD.md#en) in a disposable Debian 13 VM. The image staging check also requires the pinned cloud and text data, the hardware profile's renderer, and matching Debian package indexes.

```sh
python3 tests/release.py
ctest --test-dir build/release --output-on-failure
tools/release-version artifacts/debs
python3 tests/image.py --simulate
```

[APT upgrade options](https://manpages.debian.org/trixie/apt/apt-get.8.en.html) · [Debian Backports](https://backports.debian.org/FAQ/) · [Debian periodic updates](https://wiki.debian.org/PeriodicUpdates)
