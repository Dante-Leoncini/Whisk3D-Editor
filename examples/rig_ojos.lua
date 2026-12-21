-- Adjuntar este script al objeto padre del rig, con la jerarquía:
-- Rig/Ojos/Abiertos y Rig/Ojos/Cerrados.
-- El inspector muestra un checkbox animable llamado ojosAbiertos.
properties = {
    ojosAbiertos = true
}

local abiertos, cerrados

local function buscarOjos()
    -- Las referencias se buscan una sola vez al inicializar el script.
    abiertos = findPath("Ojos/Abiertos", self())
    cerrados = findPath("Ojos/Cerrados", self())
end

function startEditor()
    buscarOjos()
end

function start()
    buscarOjos()
    updateAnimation()
end

-- Se llama al cambiar una propiedad, al recorrer la línea de tiempo
-- y después de aplicar las animaciones durante la reproducción del juego.
function updateAnimation(frame)
    local abiertosAhora = property("ojosAbiertos")
    setVisible(abiertos, abiertosAhora)
    setVisible(cerrados, not abiertosAhora)
end
