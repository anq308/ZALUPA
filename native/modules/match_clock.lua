return {
    update = function(state, live)
        if not live then return end
        local map = state.map or {}
        local clock = map.clock_time
        if type(clock) ~= "number" or clock < 0 then
            host.metric("Match", map.game_state or "Waiting for match")
            return
        end
        local function countdown(period)
            local remaining = period - clock % period
            return string.format("%d:%02d", remaining // 60, remaining % 60)
        end
        -- Periodic clock reminders only. These do not detect map events.
        host.metric("Next minute", countdown(60))
        host.metric("Next 2-minute mark", countdown(120))
        host.metric("Next 3-minute mark", countdown(180))
        host.metric("Next 7-minute mark", countdown(420))
    end
}
