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
