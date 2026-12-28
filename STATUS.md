# حالة دانة · DanaOS status

[English](#en) · [العربية](README.md) · [الموقع](https://aalsabi.github.io/DanaOS/)

## ما الذي اختُبر؟

نسخة التطوير `2026.12.28.5` تستهدف دبيان 13 على أجهزة `amd64`. أُعيد بناء نسخة من الملفات المعدّة للنشر، ونجحت **الاختبارات الآلية الـ24 كلها** وتكوّنت تسع حزم محلية. تغطي [الاختبارات](tests/) عناصر الواجهة وإطارات النوافذ والقفل والشاشات وإدارة الأقراص والتكامل مع التطبيقات. تستخدم اختبارات السحابة مجلدات مؤقتة تحاكي الحسابات.

| التجربة | النتيجة وحدودها |
| --- | --- |
| [السكون والإيقاظ](docs/results/trust/wake.txt) | سجّل المحاكي دخول السكون الخفيف والخروج منه بعد دقيقة مع تفعيل الإقلاع الآمن و[تسجيل مفتاح الاختبار](docs/results/trust/after.txt). يظل التحقق على الأجهزة الفعلية مطلوبًا. |
| [التثبيت بجوار Windows](docs/results/trust/final-detect.txt) | اختُبر اكتشاف أقسام ويندوز ورفض القسم المستخدم. تتوفر سجلات الأقسام [قبل](docs/results/trust/win-fixed-before.txt) و[بعد](docs/results/trust/win-fixed-after.txt). لم يُختبر إقلاع مزدوج مع نسخة ويندوز مكتملة التثبيت. |
| [التحديثات](docs/results/trust/remote.txt) | حزم `1.0.0~rebuild11` مخصّصة لبيئة التطوير. ملف [البصمة](FINGERPRINT) يخص مفتاح توقيع المستودع. |

المتاح للتنزيل هو الكود وحزم التحديث. لا توجد صورة ISO منشورة. [دليل البناء](docs/BUILD.md#ar)

<a id="en"></a>

## What was tested?

Development build `2026.12.28.5` targets Debian 13 on amd64. A clean copy of the public build inputs passed **all 24 automated tests** and produced nine local packages. The [suite](tests/) covers UI behavior, window frames, locking, displays, disk management and app integration. Cloud tests use temporary local fixtures. They do not establish live provider access.

| Check | Evidence and scope |
| --- | --- |
| [Suspend and resume](docs/results/trust/wake.txt) | The VM entered s2idle and woke after a minute with Secure Boot enabled and the [test key enrolled](docs/results/trust/after.txt). Physical hardware still needs validation. |
| [Windows coexistence](docs/results/trust/final-detect.txt) | The installer recognized a Windows partition layout and rejected a mounted target. Compare the [before](docs/results/trust/win-fixed-before.txt) and [after](docs/results/trust/win-fixed-after.txt) records. Dual boot with a fully installed copy of Windows remains unverified. |
| [Updates](docs/results/trust/remote.txt) | The `1.0.0~rebuild11` packages target the development environment. [FINGERPRINT](FINGERPRINT) identifies the archive signing key. |

Source and update packages are available. The installation ISO remains unpublished. [Build guide](docs/BUILD.md#en)
