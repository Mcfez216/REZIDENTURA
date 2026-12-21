// i18n.cpp - the interface in Russian (Settings -> Language). Buttons, checkboxes, panel titles, the tabs, the launcher,
// the top bar. The game's own prose - cables, reports, files - stays in English. tr() returns the Russian for an English
// label when the language is Russian and there is one; otherwise the English. A label's hidden part (after ##) is kept.
#include "skin.h"
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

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
        {"New career", "Новая карьера"}, {"First time?", "Впервые?"}, {"Captain", "Капитан"}, {"Major", "Майор"}, {"Lieutenant-Colonel", "Подполковник"}, {"Colonel", "Полковник"}, {"Major-General", "Генерал-майор"},
        {"The goal of a career: Major-General. Each tour is marked out of 100 when it ends: product, Centre's requirements met, agents recruited and kept, operations won, less agents lost. 30 or more can bring a rank, 50 or more a faster one, and a Rezident who scores 72 or more on the last posting is made a general. Expulsion and recall cost a great deal.",
         "Цель карьеры: генерал-майор. Каждая командировка в конце оценивается из 100: материал, выполненные задания Центра, завербованные и сохранённые агенты, выигранные операции, за вычетом потерянных агентов. От 30 баллов можно получить звание, от 50 быстрее, а резидент, набравший 72 и больше в последней командировке, становится генералом. Высылка и отзыв стоят очень дорого."}, {"Start here", "Начните здесь"}, {"Training in Moscow with a guide at every step, then your first posting", "Учёба в Москве с подсказкой на каждом шаге, затем первая командировка"}, {"Play online", "Игра по сети"}, {"Load a saved game", "Загрузить игру"}, {"Service records", "Послужные списки"}, {"Settings", "Настройки"},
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
        {"Back to routine", "Обычный распорядок"}, {"Book a countersurveillance team", "Заказать контрнаблюдение"}, {"Apply for leave", "Подать на отпуск"}, {"THE OTHER SIDE", "ДРУГАЯ СТОРОНА"}, {"An unsigned letter to their station", "Анонимное письмо в их резидентуру"},
        {"A word with their man at a reception", "Шепнуть их человеку на приёме"}, {"Walk into their Embassy", "Прийти в их посольство"},
        {"Propose to Line KR: offer yourself to them on Centre's orders", "Предложить линии КР: выйти на них по заданию Центра"}, {"Cancel the leave", "Отменить отпуск"},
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
        {"Pictures", "Картинки"}, {"Pixel art", "Пиксельная графика"}, {"Period photographs", "Снимки той поры"},
        {"Period photographs: real black-and-white photographs of the city and of the things you handle (cameras, film, money), from public archives. Pixel art: every face and street drawn by hand in pixels.", "Снимки той поры: настоящие чёрно-белые фотографии города и вещей, с которыми вы работаете (фотоаппараты, плёнка, деньги), из открытых архивов. Пиксельная графика: каждое лицо и каждая улица нарисованы по пикселю."},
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
        // the pace and one-click actions
        {"Play it out for me", "Пусть решит офицер"}, {"Always play walks for me", "Прогулки всегда без меня"},
        {"Always play scenes for me", "Сцены всегда без меня"}, {"Always play moments in the street for me", "Улицу всегда без меня"},
        {"Pace", "Темп"}, {"Story", "Сюжет"}, {"Brisk", "Бодро"}, {"Fast", "Быстро"},
        {"Pace: Story", "Темп: сюжет"}, {"Pace: Brisk", "Темп: бодро"}, {"Pace: Fast", "Темп: быстро"}, {"Pace: your own", "Темп: свой"},
        {"Plan a lunch with him", "Назначить обед"}, {"Plan a lunch with her", "Назначить обед"}, {"Plan the approach", "Назначить вербовочную беседу"},
        {"Prepare his next meeting", "Подготовить следующую встречу"}, {"Prepare her next meeting", "Подготовить следующую встречу"},
        {"Open this by itself after each day", "Показывать после каждого дня"},
        {"Right-click for what can be done with him at once.", "Правый щелчок: что можно сделать сразу."},
        // the course, simple mode, WHAT NOW? (version 1.7 refinements)
        {"What now?", "Что теперь?"}, {"one click does it", "всё одним щелчком"}, {"Do it", "Сделать"}, {"Show me", "Показать"},
        {"Play to the next moment  >>", "Играть до следующего события  >>"}, {"Run on to the next moment  >>", "Дальше до следующего события  >>"},
        {"Show all screens", "Показать все экраны"}, {"Fewer screens (Simple)", "Меньше экранов (простой режим)"},
        {"Simple mode: only the screens you need; your deputy keeps the routine", "Простой режим: только нужные экраны; рутину ведёт заместитель"},
        {"Walk to your meetings and drops yourself, on a street map", "Ходить на встречи и к тайникам самому, по карте улиц"},
        {"Fill in today's orders for me", "Заполнить приказы на сегодня за меня"}, {"Tell me more (why it matters)", "Подробнее (зачем это нужно)"},
        {"Tell me more", "Подробнее"}, {"How to read these words", "Как понимать эти слова"}, {"DO THIS", "СДЕЛАЙТЕ ЭТО"},
        {"THE MORNING PAPER   -   PAGE ONE", "УТРЕННЯЯ ГАЗЕТА   -   ПЕРВАЯ ПОЛОСА"},
        // the activities and the kinds of place, in plain words
        {"Diplomat's day job (cover duties)", "Работа дипломата (прикрытие)"}, {"Write reports (paperwork)", "Писать отчёты (бумаги)"}, {"Rest", "Отдых"},
        {"Reception: meet new people", "Приём: новые знакомства"}, {"Re-check a place (casing)", "Перепроверить место (изучение)"},
        {"Scout for a new place", "Искать новое место"}, {"Check for a tail (SDR)", "Проверка на слежку (проверочный маршрут)"},
        {"Open lunch with a contact", "Открытый обед со связью"}, {"Secret meeting", "Тайная встреча"},
        {"Fill a hiding place (load dead drop)", "Заложить тайник"}, {"Empty a hiding place (dead drop)", "Изъять из тайника"},
        {"Check a chalk mark (signal site)", "Проверить метку мелом (место сигнала)"}, {"Leave a chalk mark (call-out signal)", "Оставить метку мелом (сигнал вызова)"},
        {"Line N: fill a hiding place for an illegal", "Линия Н: тайник для нелегала"}, {"Control operation (marked card)", "Контрольная операция (меченая карта)"},
        {"Meeting place", "Место встреч"}, {"Hiding place (dead drop)", "Тайник"}, {"Chalk-mark place (signal site)", "Место метки (место сигнала)"},
        {"Tail-check walk (detection route)", "Проверочный маршрут"},
        // the walk
        {"Look back (L)", "Оглянуться (L)"}, {"Take the metro (M)", "В метро (M)"}, {"Through the store (S)", "Через универмаг (S)"},
        {"Turn back, go home", "Повернуть, домой"}, {"Walk past, go home", "Пройти мимо, домой"}, {"Go through with it (Enter)", "Идти на встречу (Enter)"},
        {"Do it (Enter)", "Выполнить (Enter)"}, {"Continue", "Продолжить"},
        // losing an agent
        {"Ask Centre to look after the family", "Просить Центр позаботиться о семье"}, {"Send them money quietly, yourself", "Тайно передать им деньги самому"},
        {"Nothing. It is the job", "Ничего. Такая работа"},
        {"Ask the Zentrale to look after the family", "Просить Центр позаботиться о семье"},           // (an East German career)
        {"Say nothing; check his pages against the Zentrale's files", "Промолчать и сверить его листы с делами Центра"},
        {"The proper way: Centre pays a lawyer and a pension through a third country. It costs the station # ¤ and a cable, and the others learn that we look after our own.",
         "Как положено: Центр оплачивает адвоката и пенсию через третью страну. Резидентуре это стоит # ¤ и одну телеграмму, а остальные агенты узнают, что мы своих не бросаем."},
        {"Faster and warmer, # ¤ out of the station's purse. But it is money going to a house the police are watching: you add to the heat on yourself.",
         "Быстрее и теплее, # ¤ из кассы резидентуры. Но это деньги в дом, за которым следит полиция: интерес к вам растёт."},
        {"Costs nothing today. The family is left alone, and agents talk to each other more than you think: the rest of your network will be colder, and so will you.",
         "Сегодня это ничего не стоит. Семья остаётся одна, а агенты говорят друг с другом больше, чем вы думаете: остальная сеть охладеет, и вы тоже."},
        // a meeting with a problem: he wants out
        {"Give him a month off. No contact, a holiday, no questions", "Дать ему месяц отдыха. Без связи, отпуск, без вопросов"},
        {"Remind him of what we know about him", "Напомнить ему, что мы о нём знаем"}, {"Put money on the table (# ¤)", "Положить деньги на стол (# ¤)"},
        {"Let him go, with a handshake", "Отпустить его, пожав руку"},
        {"Right if he is worn out. If it is his belief that has gone, a month alone with his doubts will not bring it back.",
         "Верно, если всё дело в усталости. Если ушла вера, месяц наедине с сомнениями её не вернёт."},
        {"Works only if there really is something to hold, and he knows it. If not, you have made an enemy who knows your face.",
         "Сработает, только если держать его действительно есть чем, и он это знает. Иначе вы наживёте врага, который знает вас в лицо."},
        {"Right if money is what keeps him. If it is not, you have insulted him.", "Верно, если его держат деньги. Если нет, вы его оскорбите."},
        {"You lose the agent, cleanly. The others hear that we keep our word.", "Вы теряете агента, но чисто. Остальные узнают, что мы держим слово."},
        // ... his story does not fit
        {"Confront him: tell him you know he is lying", "Прямо сказать ему, что он лжёт"},
        {"Say nothing; check his pages against Centre's files", "Промолчать и сверить его листы с делами Центра"}, {"Let it pass", "Пропустить мимо ушей"},
        {"If he is lying, you may get the truth tonight. If he is not, you have called a loyal man a liar to his face.",
         "Если он лжёт, сегодня можно добиться правды. Если нет, вы назовёте лжецом в лицо верного вам человека."},
        {"Slower, and an evening at the desk. You learn without showing your hand.", "Медленнее, и вечер за столом. Вы узнаёте правду, не раскрывая карт."},
        {"Costs nothing tonight. If he is lying, Moscow will find out before you do.", "Сегодня это ничего не стоит. Если он лжёт, Москва узнает об этом раньше вас."},
        // ... he wants more money
        {"Pay, and raise his monthly money", "Заплатить и повысить ему ежемесячную плату"}, {"Refuse", "Отказать"},
        {"Ask him what it is for", "Спросить его, зачем ему деньги"},
        {"Keeps him happy. If he is greedy rather than needy, he learns that asking works.",
         "Это его порадует. Но если это жадность, а не нужда, он поймёт, что просить выгодно."},
        {"Saves money. A man who is in it for the money may take his work elsewhere.", "Экономит деньги. Тот, кто работает ради денег, может уйти к другим."},
        {"Tells you whether it is need or greed, at the price of an answer tonight.", "Покажет, нужда это или жадность, но ответа сегодня не будет."},
        // ... he thinks he is watched
        {"Stop all contact for a month", "Прекратить всякую связь на месяц"}, {"Reassure him: it is nerves", "Успокоить его: это нервы"},
        {"Change the places and the times", "Сменить места и время встреч"},
        {"Safest if it is real: there is nothing for them to see. If it is nerves, a month of work is lost.",
         "Надёжнее всего, если слежка настоящая: им нечего будет увидеть. Если это нервы, месяц работы потерян."},
        {"Right if it is nerves. If it is real, he goes on as before, straight into their hands.",
         "Верно, если это нервы. Если слежка настоящая, он продолжит как прежде, прямо к ним в руки."},
        {"A middle course: cheap, and helps a little either way.", "Средний путь: дёшево и немного помогает в любом случае."},
        // what came of it, in the daily report ({his form|her form} where the Russian must agree with a woman agent)
        {"You told him to stop everything for a month: no meetings, no documents, a holiday with his family. He cried, a little, from relief. He will be back.",
         "Вы велели {ему|ей} на месяц всё прекратить: ни встреч, ни документов, отпуск с семьёй. {Он немного поплакал|Она немного поплакала} от облегчения. {Он|Она} вернётся."},
        {"You gave him a month off. He took it, politely. It was not rest he needed; a month of thinking it over may not help you.",
         "Вы дали {ему|ей} месяц отдыха. {Он вежливо согласился|Она вежливо согласилась}. {Ему|Ей} нужен был не отдых; месяц раздумий может обернуться против вас."},
        {"You reminded him, quietly, of what is in his file and of who else would like to read it. He went pale and stayed. He will not forgive you, and he will not leave.",
         "Вы тихо напомнили {ему|ей}, что лежит в {его|её} деле и кто ещё хотел бы это прочесть. {Он побледнел и остался|Она побледнела и осталась}. {Он|Она} вам этого не простит, но и не уйдёт."},
        {"You reminded him of what we hold. He laughed at you: there is nothing in it he cannot live with. He walked out. A frightened man with nothing to lose is the most dangerous kind.",
         "Вы напомнили {ему|ей}, что у нас есть. {Он рассмеялся|Она рассмеялась} вам в лицо: с этим можно жить. {Он ушёл|Она ушла}. Напуганный человек, которому нечего терять, опаснее всех."},
        {"You put # ¤ on the table. He looked at it for a long time, and put it in his pocket. Money was the answer, this time.",
         "Вы положили на стол # ¤. {Он долго смотрел|Она долго смотрела} на деньги и {убрал|убрала} их в карман. На этот раз ответом были деньги."},
        {"You offered # ¤. He took it, and looked insulted. It is not money he is short of.",
         "Вы предложили # ¤. {Он взял|Она взяла} деньги с оскорблённым видом. {Ему|Ей} не хватает не денег."},
        {"You let him go: a handshake, a last envelope, and the promise that nobody will ever come knocking. Agents hear of these things; it makes the others braver.",
         "Вы {его|её} отпустили: рукопожатие, последний конверт и обещание, что никто никогда не постучит в дверь. Агенты узнают о таком; остальным это прибавляет смелости."},
        {"You put it to him straight. He held out for ten minutes, and then admitted it: half of last month's pages he wrote himself, at home. Better to know.",
         "Вы спросили {его|её} прямо. {Он держался|Она держалась} десять минут, а потом {признался|призналась}: половину листов за прошлый месяц {он написал сам|она написала сама}, дома. Лучше знать."},
        {"You put it to him straight. He was hurt, eloquent, and very well prepared, as if somebody had told him what to say if you ever asked. Somebody now knows you are asking.",
         "Вы спросили {его|её} прямо. {Он был обижен, красноречив и очень хорошо подготовлен|Она была обижена, красноречива и очень хорошо подготовлена}, будто кто-то заранее объяснил, что отвечать, если вы спросите. Теперь кто-то знает, что вы спрашиваете."},
        {"You accused him. He was telling the truth, and he can prove it. He has risked his neck for us for months, and tonight we called him a liar.",
         "Вы {его|её} обвинили. {Он говорил|Она говорила} правду и может это доказать. Месяцами {он рисковал|она рисковала} ради нас головой, а сегодня мы {назвали его лжецом|назвали её лгуньей}."},
        {"You said nothing and took the pages. Back at the station you set them against what Centre already holds: the dates do not agree. Now you know, and he does not know you know.",
         "Вы промолчали и взяли листы. В резидентуре вы сверили их с тем, что уже есть в Центре: даты не сходятся. Теперь вы знаете, а {он|она} не знает, что вы знаете."},
        {"You said nothing, and checked his pages against what Centre already holds. They agree in every detail. He is what he says he is.",
         "Вы промолчали и сверили {его|её} листы с тем, что уже есть в Центре. Всё сходится до мелочей. {Он тот, за кого себя выдаёт|Она та, за кого себя выдаёт}."},
        {"You let it pass. Whatever was wrong with his story goes to Moscow with your name on the covering note.",
         "Вы пропустили это мимо ушей. Что бы ни было не так в {его|её} рассказе, оно уйдёт в Москву с вашей подписью на сопроводительной записке."},
        {"You let it pass. Tired men tell untidy stories.", "Вы пропустили это мимо ушей. Усталые люди рассказывают путано.{|}"},
        {"You paid, and raised his monthly money. He smiled the smile of a man who has learned that asking works. He will ask again.",
         "Вы заплатили и повысили {ему|ей} ежемесячную плату. {Он улыбнулся|Она улыбнулась} улыбкой человека, который понял, что просить выгодно. {Он|Она} попросит снова."},
        {"You paid, and raised his monthly money. He thanked you, and meant it.",
         "Вы заплатили и повысили {ему|ей} ежемесячную плату. {Он поблагодарил|Она поблагодарила} вас, и искренне."},
        {"You said no. He said he would think about whether he can go on at these rates. He meant it.",
         "Вы отказали. {Он сказал|Она сказала}, что подумает, стоит ли продолжать за такие деньги. И это всерьёз."},
        {"You said no. He shrugged. He had to ask.", "Вы отказали. {Он пожал|Она пожала} плечами. Спросить всё же стоило."},
        {"You asked what it is for. A car, he said, then a flat, then he changed the subject. It is not a need; it is an appetite.",
         "Вы спросили, зачем {ему|ей} деньги. Машина, {сказал он|сказала она}, потом квартира, потом {он сменил|она сменила} тему. Это не нужда, это аппетит."},
        {"You asked what it is for. His mother's operation, at a private clinic, next month. He showed you the letter. It is a need, not an appetite.",
         "Вы спросили, зачем {ему|ей} деньги. Операция {его|её} матери в частной клинике, в следующем месяце. {Он показал|Она показала} вам письмо. Это нужда, а не аппетит."},
        {"You stopped all contact for a month. Whatever was moving around him had nothing to watch, and stopped moving.",
         "Вы прекратили всякую связь на месяц. То, что шевелилось вокруг {него|неё}, не нашло, за чем следить, и затихло."},
        {"You stopped all contact for a month. It was nerves; a month of work lost to them.", "Вы прекратили всякую связь на месяц. Это были нервы; месяц работы потерян.{|}"},
        {"You told him it was nothing. He believed you, and went back to the office. It was not nothing.",
         "Вы сказали {ему|ей}, что это пустяки. {Он поверил и вернулся|Она поверила и вернулась} на службу. Это были не пустяки."},
        {"You told him it was nerves, and why: the car was the wrong kind, the man had no partner. He went home steadier.",
         "Вы объяснили {ему|ей}, что это нервы, и почему: машина не та, у человека не было напарника. {Он ушёл|Она ушла} домой спокойнее."},
        {"You gave him new places and new times, and a new way of asking for a meeting. Cheap, and it would have helped either way.",
         "Вы дали {ему|ей} новые места, новое время и новый способ вызвать на встречу. Дёшево и помогло бы в любом случае."},
        {"Centre agreed, after a second cable. A lawyer from a firm nobody connects with us took the case, and an envelope reaches the family each month from \"an uncle abroad\". "
         "Your other agents will hear of it. It is the only recruiting speech that is never a lie.",
         "Центр согласился после второй телеграммы. Дело взял адвокат из фирмы, которую никто с нами не связывает, а семья каждый месяц получает конверт от «дяди из-за границы». "
         "Ваши остальные агенты об этом услышат. Это единственная вербовочная речь, в которой нет ни слова лжи.{|}"},
        {"The money went in a plain envelope through a church collection. It arrived. Somebody in the surveillance service has noted that a family under watch has money it should not have.",
         "Деньги ушли в простом конверте через церковный сбор. Они дошли. Кто-то в службе наружного наблюдения отметил, что у семьи под наблюдением появились деньги, которых быть не должно.{|}"},
        {"You filed the letter and did not answer it. A week later one of your other agents asked, too casually, what happens to people who are caught. You told him the truth, and he did not like it.",
         "Вы подшили письмо в дело и не ответили. Через неделю один из ваших агентов слишком небрежно спросил, что бывает с теми, кого поймали. Вы сказали ему правду, и ему это не понравилось.{|}"},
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

// ---- sentences with sums of money in them, and a woman's form of a man's sentence
static bool letterAt(unsigned char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c >= 0x80; }
static std::string swapWords(const std::string& s, const char* const (*M)[2], size_t n) {
    std::string out;
    size_t i = 0;
    while (i < s.size()) {
        if (letterAt((unsigned char)s[i])) {
            size_t j = i;
            while (j < s.size() && letterAt((unsigned char)s[j])) j++;
            std::string w = s.substr(i, j - i);
            for (size_t k = 0; k < n; k++) if (w == M[k][0]) { w = M[k][1]; break; }
            out += w; i = j;
        } else out += s[i++];
    }
    return out;
}
static const char* const EN_SHE[][2] = {{"himself", "herself"}, {"he", "she"}, {"He", "She"}, {"HE", "SHE"}, {"his", "her"}, {"His", "Her"}, {"him", "her"}};
static const char* const RU_SHE[][2] = {{"его", "её"}, {"Его", "Её"}, {"ему", "ей"}, {"Ему", "Ей"}, {"он", "она"}, {"Он", "Она"}, {"нём", "ней"}};
static const std::unordered_map<std::string, std::string>& sheDict() {       // the same sentences, said of a woman
    static std::unordered_map<std::string, std::string> D;
    if (D.empty())
        for (auto& kv : dict()) {
            std::string en = swapWords(kv.first, EN_SHE, 7);
            if (en != kv.first && !dict().count(en)) D[en] = strchr(kv.second, '{') ? std::string(kv.second) : swapWords(kv.second, RU_SHE, 7);
        }
    return D;
}
static const char* const CURRENCY[][2] = {{"pounds", "фунтов"}, {"dollars", "долларов"}, {"francs", "франков"}, {"lire", "лир"}, {"marks", "марок"},
                                         {"markkaa", "марок"}, {"rupees", "рупий"}, {"roubles", "рублей"}, {"schillings", "шиллингов"}};
static std::string pickForm(const std::string& s, bool she) {       // "{он|она}" -> "он" or "она"
    std::string out;
    for (size_t i = 0; i < s.size();) {
        if (s[i] == '{') {
            size_t bar = s.find('|', i), end = s.find('}', i);
            if (bar == std::string::npos || end == std::string::npos || bar > end) { out += s[i++]; continue; }
            out += she ? s.substr(bar + 1, end - bar - 1) : s.substr(i + 1, bar - i - 1);
            i = end + 1;
        } else out += s[i++];
    }
    return out;
}
std::string trn(const std::string& en0) {
    if (!g_lang) return en0;
    auto look = [](const std::string& k, std::string& out) {
        auto it = dict().find(k);
        if (it != dict().end()) { out = pickForm(it->second, false); return true; }
        auto jt = sheDict().find(k);
        if (jt != sheDict().end()) { out = pickForm(jt->second, true); return true; }
        return false;
    };
    std::string en = en0;                       // the East German career's wording, as the English one
    for (size_t k; (k = en.find("the Zentrale")) != std::string::npos;) en.replace(k, 12, "Centre");
    std::string r0;
    if (en != en0 && look(en0, r0)) return r0;
    std::string r;
    if (look(en, r)) return r;
    // sums of money: "30 pounds" is looked up as "# ¤", and put back in Russian
    std::vector<std::string> nums;
    const char* cur = nullptr;
    std::string key;
    for (size_t i = 0; i < en.size();) {
        if (en[i] >= '0' && en[i] <= '9') {
            size_t j = i;
            while (j < en.size() && en[j] >= '0' && en[j] <= '9') j++;
            nums.push_back(en.substr(i, j - i));
            key += "#";
            i = j;
            for (auto& c : CURRENCY) {
                size_t n = strlen(c[0]);
                if (en.compare(i, 1 + n, std::string(" ") + c[0]) == 0 && (i + 1 + n >= en.size() || !letterAt((unsigned char)en[i + 1 + n]))) { key += " ¤"; cur = c[1]; i += 1 + n; break; }
            }
        } else key += en[i++];
    }
    if (nums.empty() || !look(key, r)) return en0;
    std::string out;
    size_t k = 0;
    for (size_t i = 0; i < r.size();) {
        if (r[i] == '#') { out += k < nums.size() ? nums[k++] : std::string("?"); i++; }
        else if (r.compare(i, 2, "¤") == 0) { out += cur ? cur : ""; i += 2; }
        else out += r[i++];
    }
    return out;
}
std::string trLine(const std::string& line) {
    if (!g_lang) return line;
    size_t sp = line.find_first_not_of(' ');
    if (sp == std::string::npos) return line;
    std::string lead = line.substr(0, sp), body = line.substr(sp);
    std::string t = trn(body);
    if (t != body) return lead + t;
    size_t fam = body.find("'S FAMILY. ");                // "GRANIT'S FAMILY. " and what you did for them
    if (fam != std::string::npos) {
        std::string rest = body.substr(fam + 11), tr2 = trn(rest);
        if (tr2 != rest) return lead + "СЕМЬЯ " + body.substr(0, fam) + ". " + tr2;
    }
    static const std::string PAUSE = "(No contact for a month, as agreed at the table. Next meeting ";
    if (body.compare(0, PAUSE.size(), PAUSE) == 0) return lead + "(Месяц без связи, как договорились за столом. Следующая встреча " + body.substr(PAUSE.size());
    return line;
}
}  // namespace skin
