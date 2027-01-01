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
.dock{display:flex;position:fixed;z-index:10;bottom:0;left:50%;transform:translateX(-50%);width:min(100%,640px);padding:9px 10px calc(9px + env(safe-area-inset-bottom));background:#ffffff;border-top:1px solid var(--line);gap:4px;flex-wrap:nowrap}
.dock a{display:flex;align-items:center;justify-content:center;flex:1;padding:8px 3px;text-decoration:none;text-align:center;color:#516a83;font-size:14px;font-weight:650;border-radius:12px;min-height:52px;background:none}
.dock [aria-current]{background:#d8ebff;color:var(--a)}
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
.dock a{font-size:clamp(11px,3.35vw,14px);padding-inline:1px;min-width:0}
form[action="/album/settings"] label{display:block}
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
for(const [path,name] of [["/","Display"],["/#weather","Weather"],["/album","Album"],["/carousel","Carousel"],["/update","Update"]]){
  const a=document.createElement('a');a.href=path;a.textContent=name;dock.append(a);
}
document.body.append(dock);
const weather=document.querySelector('form[action="/weather"]');
if(weather)weather.previousElementSibling.id="weather";
function active(){
  const target=location.hash==="#weather"?"/#weather":location.pathname;
  for(const a of dock.children)if(a.getAttribute("href")===target)a.setAttribute('aria-current','page');else a.removeAttribute('aria-current');
}
active();window.addEventListener("hashchange",active);
if(weather&&location.hash==="#weather")weather.previousElementSibling.scrollIntoView();
const modes=document.querySelector('select[name=mode]');
if(modes){
  const tiles=document.createElement('div');tiles.className="tiles";
  function mark(){for(const b of tiles.children)b.setAttribute("aria-pressed",String(b.value===modes.value))}
  for(const o of modes.options){
    const b=document.createElement("button");b.type="button";b.value=o.value;b.textContent=o.textContent;
    b.onclick=()=>{modes.value=b.value;mark()};tiles.append(b);
  }
  modes.parentElement.after(tiles);modes.parentElement.hidden=true;mark();
  const help=document.createElement("details");
  help.innerHTML="<summary>Add to home screen</summary>Open the browser menu on Android or Share on iPhone, then choose Add to Home Screen. Local HTTP may create a shortcut only. Use Full screen where supported. The clock must be online.";
  document.body.append(help);
}
// Keep protocol strings and user-entered names untouched. Remember the source
// text to support immediate language changes without rebuilding controls.
const selector=document.querySelector('select[name=language]');
const ru=Object.fromEntries(`Display|Экран
Weather|Погода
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
