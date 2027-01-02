(()=>{
"use strict";
const css=document.createElement("style");
css.textContent=`
:root{color-scheme:light;--a:#125eaf;--bg:#eef4fa;--panel:#ffffff;--line:#c6d6e6;--dim:#48617a}
*{box-sizing:border-box}html{background:var(--bg);scroll-padding-top:80px}
body{margin:auto;padding:0 16px calc(105px + env(safe-area-inset-bottom));background:var(--bg);color:#18334e;font:16px/1.45 system-ui;max-width:640px;overflow-wrap:anywhere}
body>h1{font-size:26px;letter-spacing:-.7px;margin:12px 0 4px}body>h2{font-size:20px;margin:22px 0 10px}
header{display:flex;align-items:center;justify-content:space-between;padding:calc(10px + env(safe-area-inset-top)) 0 8px;color:var(--a);font-weight:750;letter-spacing:.13em}
body>nav:not(.dock){display:none}
body form,body section,body details{border-radius:20px;padding:16px;background:var(--panel);margin:12px 0;border:1px solid #d7e3ef}
body section form{border:0;padding:0;margin:6px 0 0}
body label,body small,body p{color:var(--dim)}body label{font-size:14px;font-weight:550;margin:8px 0}
body input,body select,body button,body summary{font:inherit;font-size:16px;min-height:48px;display:block;width:100%;margin:6px 0 12px;padding:11px;border:1px solid var(--line);border-radius:12px;background:#f7faff;color:#18334e;accent-color:var(--a);touch-action:manipulation}
body summary{cursor:pointer;background:none;margin:0;border:none;font-weight:650}
body button{background:var(--a);color:#ffffff;font-weight:700;border:none;cursor:pointer}
body button:disabled{opacity:.48}body header button,body section form button,body button[type=button]{color:var(--a);background:#e6f0fa}
body header button{width:auto;margin:0;font-size:14px}body section form button{color:#b32238}
body input[type=radio],body input[type=checkbox]{display:inline-block;width:25px;height:25px;min-height:0;margin:9px;vertical-align:middle}
body input[type=range]{padding:0}body input[type=file]{font-size:14px}
body a,body output,#gifSummary{color:var(--a)}body progress{width:100%;accent-color:var(--a);height:18px}
.pair,.tiles{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:8px}
.tiles button{font-size:15px;margin:0;color:#18334e;background:#e6f0fa;min-height:60px}
.tiles button[aria-pressed=true]{color:var(--a);box-shadow:inset 0 0 0 2px var(--a);background:#d8ebff}
.dock{position:fixed;z-index:10;bottom:0;left:50%;transform:translateX(-50%);width:min(100%,640px);display:grid;grid-template-columns:repeat(5,minmax(0,1fr));padding:7px 5px calc(7px + env(safe-area-inset-bottom));background:#fff;border-top:1px solid #d5e2ef;box-shadow:0 -4px 20px #16395f0a}
.dock a{display:flex;flex-direction:column;align-items:center;justify-content:center;gap:4px;padding:7px 0;min-height:60px;text-decoration:none;color:#536d86;font-size:clamp(10px,2.85vw,13px);line-height:1.2;font-weight:600;letter-spacing:-.15px;border-radius:14px;touch-action:manipulation}
.dock svg{width:24px;height:24px;flex-shrink:0}
.dock a[aria-current]{background:#e2f0ff;color:#115eaf}
.dock a[aria-current] svg{stroke-width:2}
.dock a:focus-visible{outline:2px solid var(--a);outline-offset:-2px}
.dock a:active{background:#edf5ff}
#gifResult{max-width:100%;margin:12px auto;border:6px solid white;border-radius:14px;background:black}
#gifResult:not([hidden]){display:block}#uploadProgress,#otaStatus{color:#884800}
.framing{border:none;margin:12px 0;padding:0;min-width:0}.framing legend{font-weight:650;font-size:15px}
.framing label{display:flex;align-items:center;margin:0;min-height:44px;cursor:pointer}
#trimRail{position:relative;height:48px;--lo:0%;--hi:100%}
#trimRail:before{content:"";position:absolute;inset:21px 13px;border-radius:4px;background:linear-gradient(to right,#cfdeed var(--lo),var(--a) var(--lo) var(--hi),#cfdeed var(--hi))}
#trimRail input{position:absolute;top:0;width:calc(100% - 26px);height:48px;appearance:none;-webkit-appearance:none;background:none;border:0;margin:0;pointer-events:none}
#trimLeft{left:0}#trimRight{right:0}
#trimRail input::-webkit-slider-thumb{-webkit-appearance:none;appearance:none;background:#fff;border:3px solid var(--a);border-radius:50%;width:26px;height:26px;pointer-events:auto;cursor:grab;box-shadow:0 2px 6px #16395f33}
#trimRail input::-moz-range-thumb{box-sizing:border-box;background:#fff;border:3px solid var(--a);border-radius:50%;width:26px;height:26px;pointer-events:auto;cursor:grab}
#trimRail input::-moz-range-track{background:transparent}
#trimRail input:focus-visible{outline:2px solid #3884ca}

form[action="/album/settings"] label,form[action="/settings"] label{display:block}
.duration{display:flex;align-items:center;gap:8px;min-height:62px;border-top:1px solid var(--line);padding:6px 0}
.duration>:first-child{flex:1;min-width:0}.duration input[type=number]{width:75px;flex-shrink:0;margin:0;text-align:center;padding:6px}
.duration label{display:flex;align-items:center;line-height:1.2}.duration input[type=checkbox]{flex-shrink:0;margin:6px 10px 6px 0}
.duration a{text-decoration:none}.duration button{width:auto;margin:0;padding:8px;font-size:14px}
body button.danger{color:#a12739;background:#fff0f2}
#storage form{padding:0;border:0}
form[action="/display"] .tiles{gap:12px}form[action="/display"] .tiles button{min-height:76px}
form[action="/display"] .tiles button:last-child:nth-child(odd){grid-column:1/-1}
form[action="/display"] button[type=submit]{margin:16px 0 0}
.still:not([hidden]){display:block;position:sticky;top:6px;z-index:2;margin:auto;border:4px solid white;border-radius:12px;box-shadow:0 2px 10px #16395f33}
#grade{padding:8px 12px}#grade label{display:block;margin:0}#grade output{float:right;font-variant-numeric:tabular-nums}
#grade input{margin:0}#grade summary{margin:0}#compare{touch-action:none;user-select:none;-webkit-touch-callout:none}
#gifResult{height:auto;box-shadow:0 3px 14px #16395f22}
[hidden]{display:none!important}
`;
document.head.append(css);
const header=document.createElement('header');
header.innerHTML='<span>AAP / SMALLTV</span><button type="button">Full screen</button>';
document.body.prepend(header);
const btn=header.querySelector('button'),root=document.documentElement;
if(!document.fullscreenEnabled||!root.requestFullscreen)btn.hidden=true;
btn.onclick=async()=>{try{if(document.fullscreenElement)await document.exitFullscreen();else await root.requestFullscreen()}catch{btn.textContent="Unavailable"}};
document.addEventListener("fullscreenchange",()=>btn.textContent=document.fullscreenElement?"Exit":"Full screen");
const dock=document.createElement("nav");dock.className="dock";
const links=[
  ["/","Display",'<rect x="2.5" y="4" width="19" height="13" rx="2.6"/><path d="M12 17v3.5M8 20.5h8"/>'],
  ["/album","Album",'<rect x="3" y="3" width="18" height="18" rx="3.5"/><circle cx="8.5" cy="8.5" r="1.5"/><path d="m3.5 17 4-4a1.5 1.5 0 0 1 2.1 0l2 2 4.1-4.1a1.5 1.5 0 0 1 2.1 0l3.2 3.2"/>'],
  ["/carousel","Carousel",'<rect x="6.8" y="4" width="10.4" height="16" rx="2"/><path d="M3.5 6H3a1 1 0 0 0-1 1v10a1 1 0 0 0 1 1h.5M20.5 6h.5a1 1 0 0 1 1 1v10a1 1 0 0 1-1 1h-.5"/>'],
  ["/settings","Settings",'<circle cx="12" cy="12" r="3.2"/><path d="M19.67,10.09 21.88,10.44 21.88,13.56 19.67,13.91 18.77,16.07 20.09,17.88 17.88,20.09 16.07,18.77 13.91,19.67 13.56,21.88 10.44,21.88 10.09,19.67 7.93,18.77 6.12,20.09 3.91,17.88 5.23,16.07 4.33,13.91 2.12,13.56 2.12,10.44 4.33,10.09 5.23,7.93 3.91,6.12 6.12,3.91 7.93,5.23 10.09,4.33 10.44,2.12 13.56,2.12 13.91,4.33 16.07,5.23 17.88,3.91 20.09,6.12 18.77,7.93Z"/>'],
  ["/update","Update",'<path d="M12 16V3m-5 5 5-5 5 5M3 14v4a2.5 2.5 0 0 0 2.5 2.5h13A2.5 2.5 0 0 0 21 18v-4"/>']
];
for(const [path,name,icon] of links){
  const a=document.createElement("a");a.href=path;
  a.innerHTML='<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">'+icon+'</svg>';
  const caption=document.createElement("span");caption.textContent=name;a.append(caption);dock.append(a);
}
document.body.append(dock);
document.querySelectorAll("button[name=remove]").forEach(b=>b.onclick=()=>confirm(root.lang==="ru"?"Удалить GIF №"+b.value+"?":"Delete GIF "+b.value+"?"));
if(location.pathname==="/"&&location.hash==="#weather")location.replace("/settings#weather");
for(const a of dock.children)if(a.getAttribute("href")===location.pathname)a.setAttribute('aria-current','page');
const modes=document.querySelector('select[name=mode]');
if(modes){
  const tiles=document.createElement('div');tiles.className="tiles";
  function mark(){for(const b of tiles.children)b.setAttribute("aria-pressed",String(b.value===modes.value))}
  for(const o of modes.options){
    const b=document.createElement("button");b.type="button";b.value=o.value;b.textContent=o.textContent;
    b.onclick=()=>{modes.value=b.value;mark()};tiles.append(b);
  }
  modes.parentElement.after(tiles);modes.parentElement.hidden=true;mark();
}
const settingsForm=document.querySelector('form[action="/settings"]');
if(settingsForm){
  const help=document.createElement("details");
  help.innerHTML="<summary>Add to home screen</summary>Open the browser menu on Android or Share on iPhone, then choose Add to Home Screen. Local HTTP may create a shortcut only. Use Full screen where supported. The clock must be online.";
  settingsForm.parentElement.append(help);
  const storage=document.getElementById("storage");
  if(storage&&location.hash==="#storage"){storage.open=true;storage.scrollIntoView();}

}
// Keep protocol strings and user-entered names untouched. Remember the source
// text to support immediate language changes without rebuilding controls.
const selector=document.querySelector('select[name=language]');
const ru=Object.fromEntries(`Display|Экран
Weather|Погода
Settings|Настройки
Apply|Применить
Save settings|Сохранить настройки
Save playlist|Сохранить плейлист
Delete|Удалить
Album storage|Память альбома
Storage unavailable|Хранилище недоступно
LittleFS capacity|Объём LittleFS
Formatting or changing capacity erases the entire album. Download GIFs first. Older firmware cannot use the expanded album.|Форматирование или смена объёма удалит все GIF. Сначала скачайте их. Старые прошивки не поддерживают расширенный альбом.
Erase all album files|Удалить все файлы альбома
Format LittleFS|Форматировать LittleFS
GIF playback follows the album selection and timings.|Выбор GIF и длительность показа каждого файла задаются в альбоме.
Album|Альбом
Carousel|Карусель
Update|Обновить
Full screen|Во весь экран
Exit|Выйти
Unavailable|Недоступно
Diagnostics|Диагностика
Screen|Режим
Language|Язык
Calendar clock|Часы
24-hour charts|Графики на сутки
5-day forecast|Прогноз на 5 дней
Sun & Moon|Солнце и Луна
Animated GIF album|Альбом GIF
Auto carousel|Автокарусель
System information|Система
Brightness (%)|Яркость (%)
Time zone|Часовой пояс
Apply display settings|Применить
Add to home screen|На главный экран
Open the browser menu on Android or Share on iPhone, then choose Add to Home Screen. Local HTTP may create a shortcut only. Use Full screen where supported. The clock must be online.|В меню Android или в разделе «Поделиться» на iPhone выберите «На экран Домой». При работе по HTTP браузер может создать только ярлык. Полноэкранный режим зависит от браузера. Часы должны быть в сети.
City search|Город
Find city|Найти город
Selected city|Выбранный город
Latitude|Широта
Longitude|Долгота
Refresh interval|Период обновления
Save weather settings|Сохранить настройки погоды
Refresh weather via browser|Обновить через браузер
Fetching weather...|Запрашиваю погоду…
Weather updated|Погода обновлена
Enter a city name|Введите город
Searching...|Поиск…
Select the city and save.|Выберите город и сохраните настройки.
No cities found|Город не найден
Search unavailable. Enter city and coordinates manually.|Поиск недоступен. Введите город и координаты вручную.
Device Wi-Fi setup|Настройка сети
Wi-Fi network name|Имя сети Wi-Fi
Wi-Fi password|Пароль Wi-Fi
Save device network|Сохранить сеть
Connect directly to the device's protected setup access point to configure its network.|Для настройки подключитесь к защищённой точке доступа прибора.
GIF album|Альбом GIF
Display settings|Настройки экрана
Playlist|Плейлист
Storage not mounted. Initializing erases only the filesystem partition (old files may be lost). Firmware and EEPROM Wi-Fi settings are not affected.|Хранилище не подключено. Инициализация сотрёт файлы в разделе LittleFS. Прошивка и настройки Wi-Fi сохранятся.
I agree to erase the filesystem partition|Разрешаю очистить файловый раздел
Initialize LittleFS|Инициализировать LittleFS
Old files (not playable)|Старые файлы (без воспроизведения)
View GIF|Посмотреть GIF
Free slot|Свободный слот
Animated GIF or WebP|Анимация GIF или WebP
Framing|Кадрирование
Crop selected square|Вырезать квадрат
Fit whole image|Вписать целиком
Dithering|Дизеринг
Colors per frame|Цветов в кадре
256 (default)|256 (по умолчанию)
FPS limit|Частота кадров
Original|Как в оригинале
Speed|Скорость
Drag the square or its lower-right corner. Sliders adjust the same crop.|Перетащите квадрат или потяните за правый нижний угол. Можно использовать ползунки.
Square size|Размер квадрата
Horizontal position|По горизонтали
Vertical position|По вертикали
Reset crop|Сбросить обрезку
First frame|Первый кадр
Last frame|Последний кадр
Smooth edges|Сглаживание
Color adjustments|Цветокоррекция
Brightness|Яркость
Contrast|Контраст
Saturation|Насыщенность
Warmth|Теплота
Hue|Оттенок
Hold original|Зажать для сравнения
Reset colors|Сбросить цвет
GIF output. Up to 800 KiB each. Crop outputs 240 × 240. Dithering may increase file size.|GIF до 800 КиБ. Квадрат 240 × 240. Дизеринг может увеличить размер.
Upload previewed GIF|Загрузить этот GIF
All 16 slots are occupied.|Все 16 слотов заняты.
Checking animation...|Проверка анимации…
Calculating…|Пересчёт…
Paused|На паузе
Not enough space. Trim frames, lower FPS or reduce colors.|Не хватает места. Обрежьте запись, уменьшите частоту кадров или число цветов.
Select at least two consecutive frames|Выберите хотя бы два соседних кадра
Clip too short for this FPS. Increase FPS or extend the range.|Слишком короткий фрагмент. Повысьте частоту кадров или расширьте диапазон.
Choose a genuinely animated GIF (2+ frames)|Выберите GIF минимум из двух кадров
Refresh album|Обновить альбом
Playback settings|Настройки воспроизведения
GIF selection|Выбор GIF
Playlist (slot order)|Все по порядку
Seconds per GIF (5–120)|Секунд на GIF (5–120)
Seconds per GIF|Секунд на GIF
Seconds per screen (5–120)|Секунд на экран (5–120)
Seconds per screen|Секунд на экран
Auto carousel plays every GIF in slot order before returning to the other screens. Seconds per GIF applies to the playlist. Seconds per screen applies to other screens and a fixed GIF slot.|Сначала проигрывается весь плейлист по порядку. Для одной закреплённой GIF действует время экрана.
Carousel screens|Экраны карусели
GIF playlist|Плейлист GIF
Save playback settings|Сохранить карусель
Choose the active screen|Выбрать активный экран
Firmware OTA|Обновление прошивки
Choose verified .bin.gz (preferred) or .bin. Do not disconnect power. Filesystem uploads are not supported.|Выберите проверенный .bin.gz (рекомендуется) или .bin. Не отключайте питание. Загрузка файловой системы не поддерживается.
Update firmware|Обновить прошивку
Back to dashboard|Вернуться к управлению
Enable ArduinoOTA for 5 minutes|Включить ArduinoOTA на 5 минут
Pauses playback. Only needed for ArduinoOTA, not browser uploads.|Приостановит показ. Требуется только для ArduinoOTA. Для обновления из браузера можно пропустить.
Simulate update|Показать процесс обновления
Choose a valid BIN or BIN.GZ file.|Выберите файл BIN или BIN.GZ.
Sending firmware... Keep power connected.|Передача прошивки. Не отключайте питание.
Transfer complete. Waiting for flash confirmation...|Файл передан. Ждём подтверждения записи…
100% - Firmware accepted. Rebooting... Check version after restart.|100% — прошивка принята. Проверьте версию после перезагрузки.
Connection lost. Result unknown. Keep power connected and check the version before retrying.|Связь прервалась. Не отключайте питание. Проверьте версию перед повтором.
Recovery / OTA service|Восстановление и обновление
Graphics and weather are paused. Firmware only; Wi-Fi settings and stored GIF files are preserved.|Графика и погода на паузе. Обновляется только прошивка. Сеть и GIF сохраняются.
Maintenance window: 5 minutes after activation or the last upload activity.|Сервисный режим длится 5 минут с момента включения или последней передачи данных.
Repeated watchdog/exception resets detected. Automatic startup is paused.|Зафиксированы повторные сбои. Автозапуск приостановлен.
Startup recovery window: 30 seconds after networking becomes available.|Восстановление доступно 30 секунд после подключения к сети.
Firmware upload (BIN or BIN.GZ)|Загрузка прошивки (BIN или BIN.GZ)
ArduinoOTA: UDP 8266 in this mode only, firmware only, existing device password.|ArduinoOTA работает только в этом режиме через UDP 8266. Используйте текущий пароль устройства.
Resume display|Возобновить показ`.split("\n").map(row=>row.split("|")));
const originalText=new WeakMap();
function translate(node){
  if(node.nodeType!==3||!node.parentElement||node.parentElement.closest('script,style,#results,select[name=zone],select[name=language]'))return;
  const raw=originalText.get(node)??node.data,key=raw.trim();
  if(!key)return;
  let value=Object.hasOwn(ru,key)?ru[key]:key;
  if(value===key&&/^(Firmware |Slot |Delete slot |Storage:|Download old file |\d+ min$)/.test(key))
    value=key.replace(/^Firmware /,"Прошивка ").replace(/^Slot /,"Слот ").replace(/^Delete slot /,"Удалить слот ").replace(/^Storage:/,"Память:").replace(" used"," занято").replace("available after reserve","доступно").replace("Download old file","Скачать старый файл").replace(" min"," мин");
  if(node.parentElement.closest("#gifSummary,#gifInfo,#uploadProgress,#otaStatus,#weatherResult,#state"))
    value=value.replace("Converting","Обработка").replace("Crop ","Вырезано ").replace("Output ","Выход ").replace(" at "," в ").replace("frames","кадр.").replace("available after upload","останется после загрузки").replace("Uploading","Загрузка").replace("KiB","КиБ").replace("sent","передано").replace("confirmed","подтверждено").replace("Sending...","Отправка…").replace("Weather unavailable","Погода недоступна").replace("Update not confirmed","Обновление не подтверждено");
  if(value===key)return;
  originalText.set(node,raw);
  const target=root.lang==="ru"?raw.replace(key,value):raw;
  if(node.data!==target)node.data=target;
}
function walk(el){
  if(el.nodeType===3)return translate(el);
  const tree=document.createTreeWalker(el,NodeFilter.SHOW_TEXT);while(tree.nextNode())translate(tree.currentNode);
}
function language(){
  root.lang=(selector?selector.value==="1":!!document.getElementById("langEN"))?"en":"ru";
  walk(document.body);
}
selector?.addEventListener("change",language);language();
new MutationObserver(records=>{for(const r of records)for(const el of r.addedNodes)walk(el)}).observe(document.body,{subtree:true,childList:true});
})();
