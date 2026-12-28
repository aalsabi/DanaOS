<div align="center">

# دانة · DanaOS

**سطح مكتب عربي وإنجليزي مبني على دبيان 13**

[موقع دانة](https://aalsabi.github.io/DanaOS/) · [English](README.en.md) · [دليل البناء](docs/BUILD.md#ar) · [حالة المشروع](STATUS.md) · [حزم التحديث](https://github.com/aalsabi/DanaOS/tree/dana-updates) · [خطة التطبيقات](docs/applications.md)

<a href="https://aalsabi.github.io/DanaOS/"><img src="website/img/files-ar.png" width="800" alt="نافذة الملفات العربية في دانة"></a>

<img width="54" src="website/img/Apps.png" alt="التطبيقات"> <img width="54" src="website/img/Delver.png" alt="الملفات"> <img width="54" src="website/img/Software.png" alt="المتجر"> <img width="54" src="website/img/Settings.png" alt="الإعدادات"> <img width="54" src="website/img/Disks.png" alt="الأقراص"> <img width="54" src="website/img/Capture.png" alt="الالتقاط"> <img width="54" src="website/img/Notes.png" alt="الملاحظات"> <img width="54" src="website/img/Preview.png" alt="المعاينة">

</div>

تجمع دانة بين مشغّل التطبيقات والملفات وإعدادات النظام وشريط القوائم والدوك في جلسة واحدة على Wayland. تقدر تختار لغة الواجهة وتضبط تنسيق التاريخ والأرقام، أو تستخدم أدوات التقاط الشاشة وقراءة النصوص وترجمتها عند توفر بيانات اللغة.

**النسخة تطويرية لأجهزة amd64.** تقدر [تنزّل الكود بصيغة ZIP](https://github.com/aalsabi/DanaOS/archive/refs/heads/main.zip) أو تستنسخ المشروع وتبنيه داخل جهاز افتراضي. صورة التثبيت ISO غير منشورة.

```sh
git clone https://github.com/aalsabi/DanaOS.git
cd DanaOS
```

## وين تلقى كل جزء؟

| المكوّن | الملفات |
| --- | --- |
| التطبيقات | [المشغّل](apps/Apps/) و[مداخل التطبيقات](apps/main.cpp) و[واجهات التطبيقات والإعدادات](kit/backend/qt/) |
| مكتبة DanaKit | [المكتبة](kit/) و[دليل المطوّر](docs/danakit.md) و[الأمثلة](examples/) |
| سطح المكتب | [الشريط والدوك](shell/) و[تكامل النوافذ](compat/) و[إضافات Wayfire](session/wayfire/) |
| الدخول والجلسة | [شاشة الدخول](login/) و[القفل](lock/) و[خدمات الجلسة](session/) |
| التثبيت والتحديثات | [إدارة النظام](session/dana-admin) و[إعدادات وسيط الإقلاع](image/) و[الحزم](packaging/) |
| البناء والاختبار | [الأدوات](tools/) و[الاختبارات](tests/) و[معمارية النظام](docs/architecture.md) |
| الموقع | [ملفات الموقع باللغتين](website/) و[جولة مصوّرة](https://aalsabi.github.io/DanaOS/) |

## التحديثات والتجربة

يحوي فرع [dana-updates](https://github.com/aalsabi/DanaOS/tree/dana-updates) تسع حزم وإصدارات الفهارس الموقّعة بمفتاح التطوير. راجع [بصمة المفتاح](FINGERPRINT) و[قيم التحقق](https://github.com/aalsabi/DanaOS/blob/dana-updates/SHA256SUMS). الحزم مخصّصة لتجربة دانة في بيئة معزولة.

يبني المشروع مكتبة DanaKit من المصدر. يحتاج مشغّل التطبيقات أيضًا إلى ثلاثة ملفات تشغيل من حزم سابقة. يجلبها [مساعد البناء](tools/prepare-sdk) ويتحقق منها داخل مجلد المشروع.

[نتائج الاختبارات وحدودها](STATUS.md) · [المصادر والحقوق](docs/credits.md) · [الإبلاغ عن مشكلة](https://github.com/aalsabi/DanaOS/issues)

كود دانة الأصلي مرخّص بموجب [GPLv3](LICENSE). راجع [حقوق المكوّنات الخارجية](docs/credits.md).
