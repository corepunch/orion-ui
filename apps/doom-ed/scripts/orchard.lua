local cost = 3

function talk(choice)
    if choice == 0 then
        return "Я Лёва. Принеси мне яблоки, и я испеку пирог!",
               "Посадить яблоню", "Посадить вишню",
               "Отдать яблоки Лёве (" .. item_count("apple") .. "/" .. cost .. ")"
    end
    if choice == 3 then
        if exchange("apple", cost, "pie", 1) then
            return "Готово! Держи тёплый яблочный пирог."
        end
        return "Нужно яблок: " .. cost .. ". Подойди к яблоне и нажми E."
    end
    if choice == 1 then
        if plant_tree("apple", 32, -48) then
            return "Вот и яблоня! Осенью испечём пирог."
        end
    else
        if plant_tree("cherry", 32, 48) then
            return "Вишня уже цветёт!"
        end
    end
    return "Здесь уже нет места для дерева."
end
