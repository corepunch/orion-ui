local yield_count = 3

function talk(choice)
    if choice == 0 then
        if not has_fruit() then
            return "На этой яблоне больше нет яблок."
        end
        return "Яблоки созрели!", "Собрать яблоки"
    end
    if harvest(yield_count) then
        return "В рюкзаке яблок: " .. item_count("apple") .. ". Отнеси их Лёве!"
    end
    return "Не удалось собрать яблоки."
end
