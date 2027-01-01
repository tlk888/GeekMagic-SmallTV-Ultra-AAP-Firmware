# Участие в проекте / Contributing

Пишите по-русски или по-английски на GitHub или GitVerse. Достаточно одной площадки. См. [кодекс поведения](CODE_OF_CONDUCT.md) и [политику безопасности](SECURITY.md).

## Как сообщить об ошибке

Укажите версию AAP, ревизию платы, режим экрана, шаги, ожидаемый и фактический результат. Если зависает интерфейс, уточните, продолжались ли анимация или ход часов. Для GIF полезны размеры кадра, задержка и показатели из `/perf.json` до и после сбоя.

Удалите из диагностики адреса, имена сетей, пароли и токены. Не прикладывайте личные сборки и дампы памяти. Об уязвимостях сообщайте по [инструкции](SECURITY.md).

## Как предложить изменение

Создайте ветку от `main`. Для изменений веб-интерфейса обновите встроенные ресурсы. Запустите подходящие проверки ниже. В запросе на слияние опишите изменение, результаты проверок и то, что осталось проверить на устройстве. Для сравнения скорости используйте один GIF и одинаковые настройки.

## English

Use Russian or English on either GitHub or GitVerse. One report is enough. Follow the [code of conduct](CODE_OF_CONDUCT.md) and [security policy](SECURITY.md).

Include the AAP version, board revision, screen mode, steps, expected result and actual behavior. If the web UI stalls, mention whether the clock or GIF kept moving. For GIF issues include dimensions, frame delay and relevant `/perf.json` readings. Remove addresses, network names, passwords and tokens. Keep private builds and memory dumps out of reports.

Branch from `main`. Regenerate embedded assets after web changes and run the relevant checks below. Describe the change, test results and outstanding hardware checks in the pull request. Compare performance using the same GIF and settings.

## Проверки / Checks

```sh
python tools/pack_web.py
node tools/test_upload.js
node tools/test_gif_only.js
python tools/test_streams.py
```

[Сборка](README.ru.md) · [Build instructions](README.md)
