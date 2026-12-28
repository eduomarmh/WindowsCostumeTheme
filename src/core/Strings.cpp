#include "core/Strings.h"

#include <array>
#include <cstddef>

namespace costume {
namespace {

struct Entry {
    const wchar_t* english;
    const wchar_t* arabic;
};

constexpr std::array<Entry, static_cast<std::size_t>(Str::Count)> kTable{{
    {L"Windows Costume Theme", L"Windows Costume Theme"},
    {L"General", L"عام"},
    {L"Name and clock", L"الاسم والساعة"},
    {L"Appearance", L"المظهر"},
    {L"Effects", L"المؤثرات"},
    {L"Winter", L"الشتاء"},
    {L"Performance", L"الأداء"},
    {L"About", L"حول البرنامج"},
    {L"Language", L"اللغة"},
    {L"Language of this window and the tray menu", L"لغة هذه النافذة وقائمة شريط المهام"},
    {L"English", L"الإنجليزية"},
    {L"Arabic", L"العربية"},
    {L"Animated wallpaper", L"الخلفية المتحركة"},
    {L"Turn off to return to your Windows wallpaper", L"عند إيقافها تعود خلفية ويندوز الأصلية"},
    {L"All displays", L"كل الشاشات"},
    {L"Turn off to use the main display only", L"عند الإيقاف تظهر على الشاشة الرئيسية فقط"},
    {L"Start with Windows", L"التشغيل مع ويندوز"},
    {L"Launch quietly when you sign in", L"يبدأ البرنامج تلقائيا عند تسجيل الدخول"},
    {L"Icon button on the wallpaper", L"زر الأيقونات على الخلفية"},
    {L"Shows or hides desktop icons with one click", L"يظهر أيقونات سطح المكتب أو يخفيها بنقرة واحدة"},
    {L"Desktop icons", L"أيقونات سطح المكتب"},
    {L"Only visibility changes, files stay in place", L"يتغير الظهور فقط وتبقى الملفات في مكانها"},
    {L"Name", L"الاسم"},
    {L"Written in neon at the lower right", L"يكتب بالنيون في أسفل يمين الشاشة"},
    {L"Show name", L"إظهار الاسم"},
    {L"Keep the frame empty when off", L"يبقى الإطار فارغا عند الإيقاف"},
    {L"Show clock", L"إظهار الساعة"},
    {L"Displayed on the upper right panel", L"تظهر على اللوحة في أعلى يمين الشاشة"},
    {L"Show date", L"إظهار التاريخ"},
    {L"Day and date below the time", L"اليوم والتاريخ أسفل الوقت"},
    {L"Time format", L"نظام الوقت"},
    {L"Applies to the wallpaper clock only", L"ينطبق على ساعة الخلفية فقط"},
    {L"12 hours", L"12 ساعة"},
    {L"24 hours", L"24 ساعة"},
    {L"Show seconds", L"إظهار الثواني"},
    {L"Updates once per second", L"يتم التحديث كل ثانية"},
    {L"Date language", L"لغة التاريخ"},
    {L"Language of the day and month", L"لغة اسم اليوم والشهر"},
    {L"Energy color", L"لون الطاقة"},
    {L"Recolors light, ribbons and neon", L"يغير لون الإضاءة والموجات والنيون"},
    {L"Motion", L"الحركة"},
    {L"Strength of the ribbon and crystal movement", L"قوة حركة الموجات والبلورات"},
    {L"Glow", L"التوهج"},
    {L"Brightness of the energy pulses", L"شدة نبضات الطاقة"},
    {L"Particles", L"الجسيمات"},
    {L"Amount of floating sparks", L"كمية الشرارات المتطايرة"},
    {L"Follow the pointer", L"التفاعل مع المؤشر"},
    {L"Depth, light and clicks on the crystal", L"العمق والإضاءة والنقر على البلورة"},
    {L"React to music", L"التفاعل مع الموسيقى"},
    {L"Only measures loudness, nothing is recorded", L"يقيس شدة الصوت فقط ولا يسجل أي شيء"},
    {L"Music card", L"بطاقة الموسيقى"},
    {L"Shows the current song with its controls", L"تعرض الأغنية الحالية مع أزرار التحكم"},
    {L"Card position", L"موضع البطاقة"},
    {L"Drag the card on the desktop to move it", L"اسحب البطاقة على سطح المكتب لتغيير موضعها"},
    {L"Winter", L"أجواء الشتاء"},
    {L"Snow falls and slowly piles up on the frames", L"يتساقط الثلج ويتراكم تدريجيا فوق الإطارات"},
    {L"Snowfall", L"كثافة الثلج"},
    {L"Amount of snow while winter is on", L"كمية الثلج عند تفعيل أجواء الشتاء"},
    {L"Snowballs", L"كرات الثلج"},
    {L"Roll, lift and stack snow, click a snowman to play", L"دحرج الثلج وكدس الكرات وانقر رجل الثلج ليلعب"},
    {L"Animate", L"تشغيل الحركة"},
    {L"Motion stops completely the rest of the time", L"تتوقف الحركة تماما في باقي الأوقات"},
    {L"On desktop", L"سطح المكتب فقط"},
    {L"Until covered", L"حتى تغطى"},
    {L"Frames per second", L"الإطارات في الثانية"},
    {L"60 is smooth, 30 saves power", L"القيمة 60 سلسة والقيمة 30 أوفر للطاقة"},
    {L"Pause on battery", L"الإيقاف على البطارية"},
    {L"Keeps the clock, stops the motion", L"تبقى الساعة وتتوقف الحركة"},
    {L"Default settings", L"الإعدادات الافتراضية"},
    {L"Restores every option except the language", L"تستعيد كل الخيارات ما عدا اللغة"},
    {L"Reset", L"استعادة"},
    {L"Developed by", L"تطوير"},
    {L"Omar Mahmoud Hosny", L"عمر محمود حسني"},
    {L"Zahran Software", L"Zahran Software"},
    {L"Apps & tools that make university life easier", L"تطبيقات وأدوات تجعل الحياة الجامعية أسهل"},
    {L"Version", L"الإصدار"},
    {L"Copyright (c) 2026 Zahran Software", L"حقوق النشر 2026 Zahran Software"},
    {L"Close the program", L"إغلاق البرنامج"},
    {L"Restores the desktop as it was", L"يعيد سطح المكتب كما كان"},
    {L"Quit", L"إغلاق"},
    {L"Turn wallpaper off", L"إيقاف الخلفية"},
    {L"Turn wallpaper on", L"تشغيل الخلفية"},
    {L"Hide desktop icons", L"إخفاء أيقونات سطح المكتب"},
    {L"Show desktop icons", L"إظهار أيقونات سطح المكتب"},
    {L"Settings", L"الإعدادات"},
    {L"Quit", L"إغلاق البرنامج"},
    {L"The graphics device could not be started. Update the display driver and try again.",
     L"تعذر تشغيل بطاقة الرسوميات. حدث برنامج التشغيل ثم أعد المحاولة."},
}};

static_assert(kTable.back().arabic != nullptr, "Every string needs both languages");

}  // namespace

const wchar_t* Text(Str id, Language language) noexcept {
    const auto& entry = kTable[static_cast<std::size_t>(id)];
    return language == Language::Arabic ? entry.arabic : entry.english;
}

}  // namespace costume
