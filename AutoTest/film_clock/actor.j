// Shared film-map helper. The scene registers its unit after placing and
// scaling it. Normal playback continues if the opt-in module is unavailable.
function FilmActorPoll takes nothing returns nothing
    local integer frame = GetLocalizedHotkey("warvk:v1;time.frameIndex")
    local integer seq
    local integer sampleNumber
    local location point
    if not filmActorRegistered then
        set point = Location(GetUnitX(filmActor), GetUnitY(filmActor))
        set filmActorRegistered = GetLocalizedHotkey("warvk:v1;wvk_film.register;d:" + I2S(GetHandleId(filmActor)) + ";r:" + R2S(GetUnitX(filmActor)) + ";r:" + R2S(GetUnitY(filmActor)) + ";r:" + R2S(GetLocationZ(point) + GetUnitFlyHeight(filmActor))) == 1
        call RemoveLocation(point)
        set point = null
        if filmActorRegistered then
            // A fresh chunk has no previous film pose to blend from.
            call SetUnitBlendTime(filmActor, 0.0)
        endif
    endif
    if filmActorRegistered then
        set seq = GetLocalizedHotkey("warvk:v1;wvk_film.sequence")
        if seq == -1 then
            call PauseTimer(GetExpiredTimer())
            call DestroyTimer(GetExpiredTimer())
            return
        endif
        if seq == 0 or seq == 22 or seq == 23 then
            if filmActorSequence != seq then
                call SetUnitAnimationByIndex(filmActor, seq)
                set filmActorSequence = seq
            endif
            set sampleNumber = GetLocalizedHotkey("warvk:v1;wvk_film.pose;i:" + I2S(seq) + ";i:" + I2S(frame))
        endif
    endif
endfunction

function FilmActorRegister takes unit u returns nothing
    if GetLocalizedHotkey("warvk:v1;module.load;s:wvk_film") == 1 then
        set filmActor = u
        call TimerStart(CreateTimer(), 0.01, true, function FilmActorPoll)
    endif
endfunction
