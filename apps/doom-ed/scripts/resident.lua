-- Выбор 0 начинает разговор. Реплика без вариантов ответа завершает его.
local topic
local met = false

function talk(choice)
    if choice == 0 then
        topic = "square"
        local greeting = met and "Рад снова тебя видеть!" or "Привет! Я Миша, здешний садовник."
        met = true
        return greeting, "Где я?", "Тебе помочь?", "До встречи!"
    end

    if topic == "square" then
        if choice == 1 then
            return "Это площадь у старой мельницы. За ней наш яблоневый сад."
        elseif choice == 2 then
            topic = "garden"
            return "Нам нужен мостик через ручей. Поможешь выбрать место?",
                   "У мельницы", "Под яблоней"
        end
        return "Заглядывай в сад за яблоками!"
    end

    if choice == 1 then
        return "Отлично! Тогда до мельницы можно будет дойти прямо из сада."
    end
    return "Хорошая идея! В тени яблони поставим ещё и скамейку."
end
