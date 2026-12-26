#ifndef LECTURAESCRITURA_H
#define LECTURAESCRITURA_H

#include <string>

// Declaraciones de funciones
int open();
int FindVertexAnimation();

// Selecciona el importador por extension y registra el archivo de origen de las mallas creadas.
bool ImportModelByExtension(const std::string& path);

bool ImportModelByExtension(const std::string& path, bool forLibrary);

// el MISMO import, con la firma que pide el callback del File browser (void(const std::string&)).
// Existe solo para no tentar a nadie a llamar a los importadores directo desde un callback.
void ImportModelCallback(const std::string& path);
#endif
