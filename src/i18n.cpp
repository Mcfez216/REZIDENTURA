// i18n.cpp - the interface in Russian (Settings -> Language). Buttons, checkboxes, panel titles, the tabs, the launcher,
// the top bar. The game's own prose - cables, reports, files - stays in English. tr() returns the Russian for an English
// label when the language is Russian and there is one; otherwise the English. A label's hidden part (after ##) is kept.
#include "skin.h"
#include <cstring>
#include <string>
#include <unordered_map>

namespace skin {
int g_lang = 0;

static const std::unordered_map<std::string, const char*>& dict() {
    static const std::unordered_map<std::string, const char*> D = {
        // the tabs and their groups
        {"Planner", "План работы"}, {"Checklist", "Памятка"}, {"Contacts", "Агентура"}, {"City map", "Карта города"}, {"Sites", "Места"}, {"Case board", "Схема связей"},
        {"Material", "Материалы"}, {"Centre", "Центр"}, {"Daily report", "Сводка"}, {"Station", "Резидентура"}, {"Surveillance", "Наружка"}, {"Accounts", "Касса"},
        {"Results", "Итоги"}, {"Private life", "Личная жизнь"}, {"Career", "Личное дело"}, {"Handbook", "Инструкция"}, {"Online", "Связь"},
        {"Today", "Сегодня"}, {"Operations", "Операции"}, {"Communications", "Связь"}, {"Personal", "Личное"}, {"World", "Мир"},
        // the top bar
        {"Funds", "Средства"}, {"Fatigue", "Усталость"}, {"Cover", "Прикрытие"}, {"Reports", "Отчёты"}, {"Rezident", "Резидент"}, {"Department", "Отдел"}, {"Watched", "Наблюдение"}, {"Surveillance", "Наблюдение"},
        {"End day", "Конец дня"}, {"Skip ahead", "Вперёд"}, {"Decision waiting", "Ждёт решения"}, {"Stand-down", "Затишье"}, {"On leave", "В отпуске"},
        {"Your boss", "Начальник"}, {"Moscow", "Москва"}, {"Watched", "Слежка"}, {"Paperwork", "Отчёты"},
        {"Taken up", "Занят"}, {"Over-tired", "Переутомление"}, {"Reports in arrears", "Отчёты просрочены"},
        // the launcher
        {"New career", "Новая карьера"}, {"Play online", "Игра по сети"}, {"Load a saved game", "Загрузить игру"}, {"Service records", "Послужные списки"}, {"Settings", "Настройки"},
        {"Officer's Handbook", "Наставление офицеру"}, {"Quit", "Выход"}, {"Play", "Играть"}, {"Back", "Назад"},
        {"Choose where to begin, your background and the rules", "Где начать, кем были раньше, правила"},
        {"The shared world, 1955-1991: other officers, every city, one calendar", "Общий мир, 1955-1991: другие офицеры, все города, один календарь"},
        {"Named saves, quick saves and the monthly backups", "Сохранения, быстрые сохранения и ежемесячные копии"},
        {"Display, windows and keys", "Экран, окна и клавиши"}, {"The manual, as a PDF", "Руководство в PDF"},
        {"Begin in", "Начать в"}, {"Background", "Прошлое"}, {"Time", "Время"}, {"Rules", "Правила"}, {"Surname", "Фамилия"}, {"World number", "Номер мира"}, {"Ironman", "Без сохранений"},
        {"Service", "Служба"}, {"Real time", "Реальное время"}, {"Turn by turn", "По ходам"},
        {"The KGB (First Chief Directorate)", "КГБ (Первое главное управление)"}, {"East German intelligence (Stasi HVA)", "Друзья: ГУР Штази"},
        {"I have an officer", "У меня есть офицер"}, {"New officer", "Новый офицер"}, {"Name", "Имя"}, {"Password", "Пароль"}, {"E-mail", "Эл. почта"}, {"Your e-mail", "Ваша почта"},
        {"Your side", "Ваша сторона"}, {"Your city", "Ваш город"}, {"Sign in", "Войти"}, {"Join the world", "Войти в мир"}, {"Show", "Показать"}, {"Copy", "Копировать"},
        {"Remember me on this computer", "Запомнить на этом компьютере"}, {"Forgotten your password?", "Забыли пароль?"}, {"Never mind", "Неважно"},
        {"Send me a new password", "Прислать новый пароль"}, {"Send me news of the world (the mailing list)", "Присылать новости мира (рассылка)"},
        {"KGB rezidentura", "Резидентура КГБ"}, {"GRU", "ГРУ"}, {"Security service", "Контрразведка"}, {"East German intelligence (Stasi)", "Друзья (Штази)"},
        {"London", "Лондон"}, {"Vienna", "Вена"}, {"Helsinki", "Хельсинки"}, {"Rome", "Рим"}, {"Paris", "Париж"}, {"New Delhi", "Нью-Дели"}, {"Washington", "Вашингтон"}, {"Berlin", "Берлин"}, {"Bonn", "Бонн"},
        {"Pause music", "Пауза"}, {"Play music", "Музыка"},
        // common buttons
        {"OK", "Хорошо"}, {"Yes", "Да"}, {"No", "Нет"}, {"Cancel", "Отмена"}, {"Close", "Закрыть"}, {"Done", "Готово"}, {"Save", "Сохранить"}, {"Send", "Отправить"},
        {"Not now", "Не сейчас"}, {"Decline", "Отказаться"}, {"Rename", "Переименовать"}, {"Paste", "Вставить"}, {"Another", "Ещё"},
        {"Return to the title screen", "В главное меню"}, {"Save and go to the title screen", "Сохранить и выйти в меню"}, {"Sign out", "Выйти"}, {"Reconnect", "Переподключиться"},
        {"Begin a new career in the world", "Начать новую карьеру в мире"}, {"More actions", "Ещё действия"},
        // the planner and orders
        {"Day planner", "План дня"}, {"Edit order...", "Изменить приказ..."}, {"Repeat for 3 weeks", "Повторить на 3 недели"}, {"Fill in the usual agenda", "Обычная повестка"},
        {"Back to routine", "Обычный распорядок"}, {"Book a countersurveillance team", "Заказать контрнаблюдение"}, {"Apply for leave", "Подать на отпуск"}, {"Cancel the leave", "Отменить отпуск"},
        {"Contact / agent", "Связь / агент"}, {"Getting there", "Как добраться"}, {"If surveillance is seen", "Если замечено наблюдение"}, {"Route", "Маршрут"},
        {"Long meeting, about two hours (untick for a ten-minute contact)", "Долгая встреча, около двух часов (снять для десятиминутного контакта)"},
        {"Give instruction (long meetings only)", "Инструктаж (только долгая встреча)"}, {"Instruction in", "Инструктаж по"}, {"Tempo of collection", "Темп работы"},
        {"Task against requirement", "Задание по требованию"}, {"Fresh cassettes to give", "Выдать кассеты"}, {"One-time pad sheets to give", "Выдать шифроблокноты"},
        {"Brush pass: twelve seconds in a crowd (packages only, no talk)", "Моментальная передача: двенадцать секунд в толпе"},
        {"Ask a small favour (builds commitment; may be refused)", "Попросить о мелкой услуге"}, {"Make him an approach", "Сделать вербовочное предложение"},
        {"Recruitment approach", "Вербовочный подход"}, {"The documents", "Документы"}, {"Line N task", "Задание линии Н"}, {"The one officer told", "Единственный посвящённый"},
        {"Dead drop", "Тайник"}, {"Signal site", "Место сигнала"}, {"Personal meetings", "Личные встречи"},
        // contacts, sites, material
        {"Contacts and agents", "Связи и агенты"}, {"His file", "Его дело"}, {"Show closed files", "Показать закрытые дела"}, {"Drinks with him", "Выпить с ним"},
        {"Watch him", "Наблюдать за ним"}, {"Sites and routes", "Места и маршруты"}, {"Site card", "Карточка места"}, {"Show struck-off sites", "Показать списанные места"},
        {"Strike site off the list", "Списать место"}, {"Stake it out", "Устроить засаду"}, {"Material received", "Полученные материалы"},
        {"Write it up...", "Написать отчёт..."}, {"Sign it and send it", "Подписать и отправить"}, {"Cable a summary of the selected item to Centre", "Телеграфировать резюме в Центр"},
        {"Requisition film (5)", "Заказать плёнку (5)"}, {"Requisition camera", "Заказать фотоаппарат"}, {"Order containers (3)", "Заказать контейнеры (3)"},
        {"Draw one-time pads", "Получить шифроблокноты"}, {"Ask Centre for supplementary funds", "Запросить дополнительные средства"}, {"Order a listening device", "Заказать подслушивающее устройство"},
        {"Rent a safe flat...", "Снять конспиративную квартиру..."}, {"Rent it", "Снять"}, {"Pass off the newspapers as a source...", "Выдать газеты за источник..."},
        {"Your safe and the stores", "Ваш сейф и склад"}, {"Safe No. 3", "Сейф № 3"},
        // the city map
        {"Go there", "Идти туда"}, {"Look about you  (10 min)", "Осмотреться  (10 мин)"}, {"Sit in a cafe and watch  (1 h)", "Посидеть в кафе  (1 ч)"},
        {"Search here for a new site  (1 h)", "Искать новое место  (1 ч)"}, {"Where you are", "Где вы"},
        // centre, report, station, surveillance
        {"Cables", "Телеграммы"}, {"Cable", "Телеграмма"}, {"Mark all as read", "Отметить всё прочитанным"}, {"Show routine traffic", "Показать рутинные"},
        {"Centre's requirements", "Задания Центра"}, {"Requirement", "Задание"}, {"Newspaper", "Газета"}, {"Fold it up", "Сложить"}, {"Officers of the station", "Офицеры резидентуры"},
        {"Report him to Directorate K", "Доложить в Управление К"}, {"Appoint", "Назначить"}, {"Name the traitor...", "Назвать предателя..."}, {"Morning brief", "Утренняя сводка"},
        {"The watchers", "Наружка"}, {"The watchers' cars", "Машины наружки"}, {"Surveillance checks", "Проверки на наблюдение"}, {"Opposition", "Противник"}, {"Your file", "Ваше дело"},
        {"Cash book", "Кассовая книга"}, {"Account", "Счёт"}, {"Activity", "Деятельность"}, {"Officer's file", "Личное дело"}, {"Service record", "Послужной список"},
        {"Notebook", "Записная книжка"}, {"Export as a text file", "Сохранить как текст"}, {"Contents", "Содержание"}, {"Open the handbook (PDF)", "Открыть руководство (PDF)"},
        {"Open the handbook as a PDF", "Открыть руководство в PDF"}, {"End the course", "Закончить курсы"}, {"What can be done", "Что можно сделать"}, {"Men everybody is after", "За кем охотятся все"},
        {"Diplomats of interest", "Дипломаты под подозрением"}, {"Ask the Foreign Office to expel him", "Просить МИД выслать его"}, {"Circle", "Круг"}, {"District", "Район"}, {"Looking for", "Ищем"},
        // online
        {"In the world", "В мире"}, {"Channels", "Каналы"}, {"The gazette", "Бюллетень"}, {"Honour board", "Доска почёта"}, {"Noticeboard", "Доска объявлений"},
        {"Joint operations", "Совместные операции"}, {"Corporations", "Корпорации"}, {"Found it", "Основать"}, {"Accept the invitation", "Принять приглашение"},
        {"Leave the corporation", "Выйти из корпорации"}, {"Pin it up", "Повесить"}, {"Take it down", "Снять"}, {"Come in with him", "Присоединиться"},
        {"Ask him to come in with you", "Позвать его в операцию"}, {"Cover colleagues who ask: also while I am away", "Прикрывать коллег по просьбе: и в моё отсутствие"},
        {"Everything", "Всё"}, {"Faction", "Сторона"}, {"Corporation", "Корпорация"}, {"Private", "Личное"},
        // settings
        {"Sound effects", "Звуковые эффекты"}, {"A click on buttons", "Щелчок кнопок"}, {"Music on the title screen", "Музыка в главном меню"},
        {"Keep the music playing at the desk", "Музыка и за рабочим столом"}, {"The city in the background (traffic, rain, its own sounds)", "Город на фоне (улица, дождь, свои звуки)"},
        {"Explanations when the mouse rests on things", "Подсказки при наведении"}, {"Show a short notice of what happened after each day", "Краткая сводка после каждого дня"},
        {"After End Day, turn to the cables or the report by itself", "После конца дня: к телеграммам или сводке"}, {"Full screen  (F11)", "Полный экран  (F11)"},
        {"Windows may leave the main window (for a second monitor)", "Окна можно выносить (для второго монитора)"}, {"Remember where the windows were, between sessions", "Запоминать положение окон"},
        {"Reset windows", "Сбросить окна"}, {"Close all windows", "Закрыть все окна"}, {"Put them all back", "Вернуть все"},
        {"when a new cable arrives", "когда приходит телеграмма"}, {"when something important happens (marked *** in the report)", "когда происходит важное (*** в сводке)"},
        {"on the morning of a meeting with one of your own agents", "утром перед встречей с вашим агентом"}, {"authorise the approach once sanctioned", "разрешить подход после санкции"},
        {"Language", "Язык"},
        {"Suggest another name", "Другое имя"}, {"Put a team on him", "Поставить бригаду"}, {"Repeat", "Повторять"}, {"Close without sending", "Закрыть, не отправляя"},
        {"Invite him for a drink", "Пригласить выпить"}, {"Social circle", "Круг общения"}, {"Return all windows to the desk", "Вернуть все окна на стол"},
        {"Clear order (routine)", "Отменить приказ (распорядок)"}, {"Use the standard agenda", "Обычная повестка"}, {"Found the corporation", "Основать корпорацию"},
        {"Post the note", "Повесить записку"}, {"Remove the note", "Снять записку"}, {"Join the operation", "Присоединиться к операции"},
        {"Invite him to the operation", "Пригласить в операцию"}, {"Close the newspaper", "Закрыть газету"}, {"Occupied", "Занят"}, {"Lying low", "Затишье"},
        {"Guide me through the course, step by step", "Пошаговые подсказки на курсах"}, {"Show the tour of the desk again", "Показать обзор стола ещё раз"},
        {"Next", "Далее"}, {"Skip the tour", "Пропустить обзор"}, {"Finish the tour", "Завершить обзор"},
        {"Keyboard shortcuts", "Клавиши"}, {"Keyboard shortcuts  (F3)", "Клавиши  (F3)"},
        // decisions and notes
        // the officer's own hands, health, the radio post, the calendar, readability (batch 4)
        {"See the Embassy doctor", "К врачу посольства"}, {"Develop it yourself...", "Проявить самому..."}, {"Encipher a cable yourself...", "Зашифровать телеграмму самому..."},
        {"Hand it to the radio room", "Отдать в радиорубку"}, {"Leave it to the cipher clerk", "Оставить шифровальщику"}, {"Into the stop bath", "В стоп-ванну"},
        {"Leave it to the technical officer", "Оставить технику"}, {"The darkroom", "Фотолаборатория"}, {"The one-time pad", "Шифроблокнот"},
        {"THE RADIO POST ON THE ROOF", "РАДИОПОСТ НА КРЫШЕ"}, {"THE EMBASSY CALENDAR", "КАЛЕНДАРЬ ПОСОЛЬСТВА"}, {"Listening to", "Слушает"}, {"Radio post", "Радиопост"},
        {"The watchers' radio nets", "Радиосети наружки"}, {"The police and the army", "Полиция и армия"}, {"The government's telex lines", "Правительственный телекс"},
        {"Colours for colour-blind eyes (good news in blue, bad news in orange, instead of green and red)", "Цвета для дальтоников (хорошее синим, плохое оранжевым)"},
        {"High contrast: faded ink and pencil drawn dark", "Высокий контраст: бледные чернила и карандаш темнее"},
        {"Plain paper: no grain, wear, film or weather drawn over the desk", "Чистая бумага: без зерна, потёртостей и погоды"},
        {"Text size (menus, lists, buttons and decisions)", "Размер текста (меню, списки, кнопки, решения)"},
        // the personal column, the broadcast, the desk at Centre, the faces in the street (batch 5)
        {"Small advertisement...", "Объявление в газете..."}, {"Last night's broadcast...", "Ночная радиопередача..."}, {"The broadcast", "Радиопередача"},
        {"Not tonight", "Не сегодня"}, {"Faces on the way", "Лица по дороге"}, {"None of them twice", "Никого дважды"},
        {"Genuine", "Подлинный"}, {"Doubtful", "Сомнительный"}, {"Fabricated", "Выдумщик"},
        {"Sign your patron's memorandum", "Подписать записку покровителя"}, {"Sign the other camp's", "Подписать записку другого лагеря"}, {"Sign nothing", "Ничего не подписывать"},
        {"THE DESK: THREE CASES FROM OTHER STATIONS", "ЗА СТОЛОМ: ТРИ ДЕЛА ИЗ ДРУГИХ РЕЗИДЕНТУР"}, {"THE MEMORANDUM", "ЗАПИСКА"}, {"THE CODEBOOK", "КОДОВАЯ ТАБЛИЦА"},
        {"Heard", "Принято"}, {"Pad sheet", "Лист блокнота"}, {"Your working", "Расчёт"},
        {"A decision", "Решение"}, {"Note", "Записка"}, {"Writing it up", "Отчёт в Центр"}, {"The week's newspaper", "Газета недели"}, {"Save to a file", "Сохранить в файл"},
    };
    return D;
}

const char* tr(const char* en) {
    if (!g_lang || !en) return en;
    auto it = dict().find(en);
    return it == dict().end() ? en : it->second;
}
std::string tr(const std::string& en) {
    if (!g_lang) return en;
    size_t h = en.find("##");
    std::string shown = h == std::string::npos ? en : en.substr(0, h);
    auto it = dict().find(shown);
    if (it == dict().end()) return en;
    return std::string(it->second) + (h == std::string::npos ? std::string() : en.substr(h));
}
}  // namespace skin
