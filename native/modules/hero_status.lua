return {
    update = function(state, live)
        if not live then
            host.metric("Status", "Waiting for a fresh Dota snapshot")
            return
        end
        local hero = state.hero or {}
        local player = state.player or {}
        host.metric("Hero", hero.name or "No hero selected")
        host.metric("Level", tostring(hero.level or "--"))
        if hero.health and hero.max_health and hero.max_health > 0 then
            host.metric("Health", string.format("%d / %d (%.0f%%)", hero.health, hero.max_health, 100 * hero.health / hero.max_health))
            if hero.alive == false then
                host.metric("Respawn", tostring(hero.respawn_seconds or "--") .. " s")
            elseif hero.health / hero.max_health < 0.25 then
                host.metric("Warning", "LOW HEALTH")
            end
        end
        host.metric("Gold", tostring(player.gold or "--"))
        host.metric("Last hits / denies", tostring(player.last_hits or "--") .. " / " .. tostring(player.denies or "--"))
    end
}
