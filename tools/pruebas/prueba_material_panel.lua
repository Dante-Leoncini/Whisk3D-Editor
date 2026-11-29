-- ==========================================================================
--  LOS VALORES DE UN MATERIAL desde lua: setMaterial / getMaterial (prueba_material_panel.w3s los lee con luaprops,
--  que corre el cuerpo del script con la API). Cada propiedad dice si la llamada hizo lo que tenia que
-- ==========================================================================
setMaterial("Material", "lines", true)
setMaterial("Material", "filtering", false)
setMaterial("Material", "ior", 9)            -- (se recorta al rango: 3)
properties = {
  ior = getMaterial("Material", "ior"),
  filtering = getMaterial("Material", "filtering") and 1 or 0,
  lines = getMaterial("Material", "lines") and 1 or 0,
  missing = (getMaterial("Material", "nada") == nil) and 1 or 0,     -- (una propiedad que no existe: nil)
  nomat = (setMaterial("NoExiste", "ior", 1) == false) and 1 or 0,  -- (un material que no esta: false)
}
