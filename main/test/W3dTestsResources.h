#ifndef W3D_TESTS_RESOURCES_H
#define W3D_TESTS_RESOURCES_H
#include <string>
#include <sstream>

// ============================================================================
//  W3dPruebasRecursos — comandos de harness de RECURSOS, CARGA y FORMATOS.
//
//  W3dRunCommand consulta este modulo antes de los de test/commands/.
//  Si reconoce el comando, marca handled y devuelve el resultado.
//  En caso contrario, deja los argumentos intactos para el modulo siguiente.
// ============================================================================
bool W3dTestsResourcesCmd(const std::string& cmd, std::istringstream& ss,
                           std::string& err, bool& handled);

#endif
