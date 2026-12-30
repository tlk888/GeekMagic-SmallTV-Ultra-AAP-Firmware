const weatherForm=document.getElementById('weatherRefresh').form,weatherResult=document.getElementById('weatherResult');
const savedLat=document.getElementById('lat').value,savedLon=document.getElementById('lon').value;
let refreshing=false;async function refreshWeather(force=false){if(refreshing)return;refreshing=true;const ctrl=new AbortController(),timer=setTimeout(()=>ctrl.abort(),20000);try{if(!force){const d=await (await fetch('/status.json',{signal:ctrl.signal,cache:'no-store'})).json();if(d.weather_valid&&d.forecast_valid&&d.weather_age_seconds<Number(document.getElementById('weatherInterval').value)*60)return;}weatherResult.textContent='Fetching weather...';const u='https://api.open-meteo.com/v1/forecast?latitude='+encodeURIComponent(savedLat)+'&longitude='+encodeURIComponent(savedLon)+'&current=temperature_2m,weather_code,is_day,relative_humidity_2m,wind_speed_10m,surface_pressure&wind_speed_unit=ms&hourly=temperature_2m,precipitation_probability&daily=temperature_2m_min,temperature_2m_max,weather_code,precipitation_probability_max,sunrise,sunset&timezone=auto&timeformat=unixtime&forecast_hours=24&forecast_days=5';
const res=await fetch(u,{signal:ctrl.signal});if(!res.ok)throw Error('Weather HTTP '+res.status);const body=await res.text();
const sent=await fetch('/weather/data',{signal:ctrl.signal,method:'POST',body:new URLSearchParams({csrf:weatherForm.elements.csrf.value,lat:savedLat,lon:savedLon,data:body})});
if(!sent.ok)throw Error('Device HTTP '+sent.status);weatherResult.textContent='Weather updated';}catch(e){weatherResult.textContent='Weather unavailable: '+e.message;}finally{clearTimeout(timer);refreshing=false;}}
document.getElementById('weatherRefresh').onclick=()=>refreshWeather(true);const checkWeather=()=>{if(!document.hidden)refreshWeather()};setTimeout(checkWeather,15000);setInterval(checkWeather,60000);
const q=document.getElementById('query'),r=document.getElementById('results'),h=document.getElementById('hint');let cities=[];
function choose(){const c=cities[Number(r.value)];if(!c)return;document.getElementById('city').value=c.name;document.getElementById('lat').value=c.latitude;document.getElementById('lon').value=c.longitude;}
r.onchange=choose;document.getElementById('search').onclick=async()=>{if(q.value.trim().length<2){h.textContent='Enter a city name';return;}h.textContent='Searching...';
try{const res=await fetch('https://geocoding-api.open-meteo.com/v1/search?count=10&language=ru&name='+encodeURIComponent(q.value.trim()));
if(!res.ok)throw Error();cities=(await res.json()).results||[];r.replaceChildren();r.style.display=cities.length?'block':'none';
for(let i=0;i<cities.length;i++){const c=cities[i];r.add(new Option([c.name,c.admin1,c.country].filter(Boolean).join(', '),i));}
h.textContent=cities.length?'Select the city and save.':'No cities found';if(cities.length)choose();}
catch(e){h.textContent='Search unavailable. Enter city and coordinates manually.';}};
