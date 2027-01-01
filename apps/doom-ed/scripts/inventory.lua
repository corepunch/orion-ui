-- Секунды игры. 0 отключает соответствующий таймер.
hunger_seconds = 60
regrow_seconds = 120

-- Сытость от 0 до 10. Верните 0, чтобы оставить предмет в рюкзаке.
function use(item, fullness)
    if fullness >= 10 then
        return 0, "Я уже сыт!"
    end
    if item == "pie" then
        return 6, "Ммм, яблочный пирог!"
    end
    return 2, "Хрустящее яблоко!"
end
