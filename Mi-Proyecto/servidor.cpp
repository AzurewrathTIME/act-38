#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <cstring>
#include <cstdlib>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <csignal>
#include <sqlite3.h>
#include <memory>
#include <unordered_map>
#include <random>
#include <ctime>

using namespace std;

#define INVALID_SOCKET -1
#define CLOSE_SOCKET close

struct Sesion {
    string usuario;
    string rol;
    time_t creada;
    time_t ultimaActividad;
    time_t expira;
};

class Usuario {
protected:
    string nombre;
    string usuario;
    string contrasena;
    string rol;

public:
    Usuario() = default;

    Usuario(string n, string u, string c, string r)
        : nombre(n), usuario(u), contrasena(c), rol(r) {}

    virtual ~Usuario() {}

    string getNombre()     const { return nombre; }
    string getUsuario()    const { return usuario; }
    string getContrasena() const { return contrasena; }
    string getRol()        const { return rol; }

    void setNombre(string n)     { nombre = n; }
    void setUsuario(string u)    { usuario = u; }
    void setContrasena(string c) { contrasena = c; }
    void setRol(string r)        { rol = r; }

    virtual string obtenerMenu() const = 0;

    bool esValido() const {
        return !nombre.empty() && !usuario.empty() && !contrasena.empty() && !rol.empty();
    }
};

class Alumno : public Usuario {
public:
    Alumno(string n, string u, string c) : Usuario(n, u, c, "alumno") {}
    string obtenerMenu() const override {
        return "[Menu Alumno]\n  1. Ver calificaciones\n  2. Ver materias\n  3. Ver horario\n";
    }
};

class Maestro : public Usuario {
public:
    Maestro(string n, string u, string c) : Usuario(n, u, c, "maestro") {}
    string obtenerMenu() const override {
        return "[Menu Maestro]\n  1. Ver mis materias\n  2. Registrar calificaciones\n  3. Ver lista de alumnos\n";
    }
};

class Administrador : public Usuario {
public:
    Administrador(string n, string u, string c) : Usuario(n, u, c, "admin") {}
    string obtenerMenu() const override {
        return "[Menu Administrador]\n  1. Gestionar usuarios\n  2. Ver reportes\n  3. Configuracion del sistema\n";
    }
};

class BaseDatosSQL {
private:
    sqlite3* db;
    string rutaArchivo;
    bool conectada;

public:
    BaseDatosSQL(const string& ruta) : rutaArchivo(ruta), db(nullptr), conectada(false) {}
    ~BaseDatosSQL();

    bool conectar();
    void desconectar();

    bool guardarUsuario(const Usuario& u);
    bool actualizarUsuario(const Usuario& u);
    bool eliminarUsuario(const string& usuario);
    unique_ptr<Usuario> buscarUsuario(const string& usuario);
    vector<unique_ptr<Usuario>> listarUsuarios();
    bool existeUsuario(const string& usuario);
};

BaseDatosSQL::~BaseDatosSQL() {
    desconectar();
}

bool BaseDatosSQL::conectar() {
    int rc = sqlite3_open(rutaArchivo.c_str(), &db);
    if (rc != SQLITE_OK) {
        cerr << "[DB] Error al abrir: " << sqlite3_errmsg(db) << "\n";
        return false;
    }
    conectada = true;

    const char* sql =
        "CREATE TABLE IF NOT EXISTS usuarios ("
        " usuario TEXT PRIMARY KEY,"
        " nombre TEXT NOT NULL,"
        " contrasena TEXT NOT NULL,"
        " rol TEXT NOT NULL)";

    char* err = nullptr;
    rc = sqlite3_exec(db, sql, nullptr, nullptr, &err);
    if (rc != SQLITE_OK) {
        cerr << "[DB] Error al crear tabla: " << err << "\n";
        sqlite3_free(err);
        return false;
    }
    return true;
}

void BaseDatosSQL::desconectar() {
    if (db) {
        sqlite3_close(db);
        db = nullptr;
        conectada = false;
    }
}

bool BaseDatosSQL::guardarUsuario(const Usuario& u) {
    if (!conectada) return false;
    const char* sql = "INSERT INTO usuarios (usuario, nombre, contrasena, rol) VALUES (?, ?, ?, ?)";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;

    sqlite3_bind_text(stmt, 1, u.getUsuario().c_str(),    -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, u.getNombre().c_str(),     -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, u.getContrasena().c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, u.getRol().c_str(),        -1, SQLITE_TRANSIENT);

    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE;
}

bool BaseDatosSQL::actualizarUsuario(const Usuario& u) {
    if (!conectada) return false;
    const char* sql = "UPDATE usuarios SET nombre = ?, contrasena = ?, rol = ? WHERE usuario = ?";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;

    sqlite3_bind_text(stmt, 1, u.getNombre().c_str(),     -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, u.getContrasena().c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, u.getRol().c_str(),        -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, u.getUsuario().c_str(),    -1, SQLITE_TRANSIENT);

    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE;
}

bool BaseDatosSQL::eliminarUsuario(const string& usuario) {
    if (!conectada) return false;
    const char* sql = "DELETE FROM usuarios WHERE usuario = ?";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;

    sqlite3_bind_text(stmt, 1, usuario.c_str(), -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE;
}

unique_ptr<Usuario> crearUsuarioDesdeFila(sqlite3_stmt* stmt) {
    string nombre   ((const char*)sqlite3_column_text(stmt, 0));
    string usuario  ((const char*)sqlite3_column_text(stmt, 1));
    string contra   ((const char*)sqlite3_column_text(stmt, 2));
    string rol      ((const char*)sqlite3_column_text(stmt, 3));

    if (rol == "alumno") return make_unique<Alumno>(nombre, usuario, contra);
    if (rol == "maestro") return make_unique<Maestro>(nombre, usuario, contra);
    if (rol == "admin") return make_unique<Administrador>(nombre, usuario, contra);

    return nullptr;
}

unique_ptr<Usuario> BaseDatosSQL::buscarUsuario(const string& usuario) {
    if (!conectada) return nullptr;

    const char* sql = "SELECT nombre, usuario, contrasena, rol FROM usuarios WHERE usuario = ?";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) return nullptr;

    sqlite3_bind_text(stmt, 1, usuario.c_str(), -1, SQLITE_TRANSIENT);

    unique_ptr<Usuario> resultado = nullptr;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        resultado = crearUsuarioDesdeFila(stmt);
    }

    sqlite3_finalize(stmt);
    return resultado;
}

vector<unique_ptr<Usuario>> BaseDatosSQL::listarUsuarios() {
    vector<unique_ptr<Usuario>> lista;
    if (!conectada) return lista;

    const char* sql = "SELECT nombre, usuario, contrasena, rol FROM usuarios";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) return lista;

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        if (auto u = crearUsuarioDesdeFila(stmt)) {
            lista.push_back(std::move(u));
        }
    }

    sqlite3_finalize(stmt);
    return lista;
}

bool BaseDatosSQL::existeUsuario(const string& usuario) {
    if (!conectada) return false;
    const char* sql = "SELECT COUNT(*) FROM usuarios WHERE usuario = ?";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;

    sqlite3_bind_text(stmt, 1, usuario.c_str(), -1, SQLITE_TRANSIENT);
    
    bool existe = false;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        existe = sqlite3_column_int(stmt, 0) > 0;
    }
    sqlite3_finalize(stmt);
    return existe;
}

class Servidor {
private:
    int puerto;
    int socketServidor;
    string carpetaPublic;
    BaseDatosSQL baseDatos;
    unordered_map<string, Sesion> sesiones;
    static const int DURACION_SESION = 3600;

    int crearSocket();
    string leerPeticionCompleta(int cliente);
    void enviarRespuesta(int cliente, const string& respuesta);

    string extraerMetodo(const string& peticion) const;
    string extraerRuta(const string& peticion) const;
    string extraerCuerpo(const string& peticion) const;
    string extraerCookie(const string& peticion, const string& nombre);
    string normalizarRuta(string ruta) const;
    string obtenerMIME(const string& ruta) const;
    string construirRespuesta(int codigo, const string& mime, const string& cuerpo) const;
    string construirRespuestaConCookie(int codigo, const string& mime, const string& cuerpo, const string& setCookie) const;

    string manejarAPI(const string& peticion, const string& ruta, const string& metodo, const string& cuerpo);
    string servirArchivo(const string& ruta) const;

    string leerArchivo(const string& ruta) const;
    string escaparJSON(const string& s) const;
    string extraerValorJSON(const string& json, const string& clave) const;

    string generarSessionId();
    string crearSesion(const string& usuario, const string& rol);
    bool validarSesion(const string& id, Sesion& salida);

public:
    Servidor(int p, string cp, string rutaBD)
        : puerto(p), socketServidor(INVALID_SOCKET), carpetaPublic(cp), baseDatos(rutaBD) {}

    ~Servidor();
    void ejecutar();
};

Servidor::~Servidor() {
    if (socketServidor != INVALID_SOCKET) {
        CLOSE_SOCKET(socketServidor);
    }
}

int Servidor::crearSocket() {
    socketServidor = socket(AF_INET, SOCK_STREAM, 0);
    if (socketServidor == INVALID_SOCKET) return INVALID_SOCKET;

    int opt = 1;
    setsockopt(socketServidor, SOL_SOCKET, SO_REUSEADDR, (const char*)&opt, sizeof(opt));

    sockaddr_in dir;
    memset(&dir, 0, sizeof(dir));
    dir.sin_family = AF_INET;
    dir.sin_addr.s_addr = INADDR_ANY;
    dir.sin_port = htons(puerto);

    if (bind(socketServidor, (sockaddr*)&dir, sizeof(dir)) != 0) return INVALID_SOCKET;
    if (listen(socketServidor, 10) != 0) return INVALID_SOCKET;

    return socketServidor;
}

string Servidor::leerPeticionCompleta(int cliente) {
    string peticion;
    char buffer[4096];

    while (peticion.find("\r\n\r\n") == string::npos) {
        int n = recv(cliente, buffer, sizeof(buffer), 0);
        if (n <= 0) return peticion;
        peticion.append(buffer, n);
    }

    size_t posFin = peticion.find("\r\n\r\n");
    string cabeceras = peticion.substr(0, posFin);

    int contentLength = 0;
    size_t p = cabeceras.find("Content-Length:");
    if (p != string::npos) {
        size_t fin = cabeceras.find("\r\n", p);
        if (fin == string::npos) fin = cabeceras.size();
        string valor = cabeceras.substr(p + 15, fin - (p + 15));
        size_t i = valor.find_first_not_of(" \t");
        if (i != string::npos) valor = valor.substr(i);
        try { contentLength = stoi(valor); } catch (...) {}
    }

    size_t bodyInicio = posFin + 4;
    while (peticion.size() - bodyInicio < (size_t)contentLength) {
        int n = recv(cliente, buffer, sizeof(buffer), 0);
        if (n <= 0) break;
        peticion.append(buffer, n);
    }

    return peticion;
}

void Servidor::enviarRespuesta(int cliente, const string& respuesta) {
    send(cliente, respuesta.c_str(), respuesta.length(), 0);
}

string Servidor::extraerMetodo(const string& peticion) const {
    size_t fin = peticion.find("\r\n");
    string primera = peticion.substr(0, fin);
    size_t p = primera.find(' ');
    return (p != string::npos) ? primera.substr(0, p) : "";
}

string Servidor::extraerRuta(const string& peticion) const {
    size_t fin = peticion.find("\r\n");
    string primera = peticion.substr(0, fin);
    size_t p1 = primera.find(' ');
    if (p1 == string::npos) return "/";
    size_t p2 = primera.find(' ', p1 + 1);
    if (p2 == string::npos) return "/";
    return primera.substr(p1 + 1, p2 - p1 - 1);
}

string Servidor::extraerCuerpo(const string& peticion) const {
    size_t pos = peticion.find("\r\n\r\n");
    return (pos != string::npos) ? peticion.substr(pos + 4) : "";
}

string Servidor::extraerCookie(const string& peticion, const string& nombre) {
    size_t pos = peticion.find("Cookie:");
    if (pos == string::npos) return "";

    size_t fin = peticion.find("\r\n", pos);
    if (fin == string::npos) fin = peticion.size();

    string cookies = peticion.substr(pos + 7, fin - pos - 7);

    stringstream ss(cookies);
    string par;
    while (getline(ss, par, ';')) {
        size_t i = par.find_first_not_of(" \t");
        if (i != string::npos) par = par.substr(i);

        size_t igual = par.find('=');
        if (igual == string::npos) continue;

        string key   = par.substr(0, igual);
        string value = par.substr(igual + 1);

        if (key == nombre) return value;
    }
    return "";
}

string Servidor::normalizarRuta(string ruta) const {
    size_t q = ruta.find('?');
    if (q != string::npos) ruta = ruta.substr(0, q);
    size_t h = ruta.find('#');
    if (h != string::npos) ruta = ruta.substr(0, h);
    if (ruta == "/" || ruta.empty()) ruta = "/index.html";
    return ruta;
}

string Servidor::obtenerMIME(const string& ruta) const {
    if (ruta.size() >= 5 && ruta.substr(ruta.size() - 5) == ".html") return "text/html; charset=utf-8";
    if (ruta.size() >= 4 && ruta.substr(ruta.size() - 4) == ".css")  return "text/css; charset=utf-8";
    if (ruta.size() >= 3 && ruta.substr(ruta.size() - 3) == ".js")   return "application/javascript; charset=utf-8";
    if (ruta.size() >= 4 && ruta.substr(ruta.size() - 4) == ".png")  return "image/png";
    if (ruta.size() >= 4 && ruta.substr(ruta.size() - 4) == ".jpg")  return "image/jpeg";
    if (ruta.size() >= 5 && ruta.substr(ruta.size() - 5) == ".jpeg") return "image/jpeg";
    if (ruta.size() >= 4 && ruta.substr(ruta.size() - 4) == ".gif")  return "image/gif";
    if (ruta.size() >= 4 && ruta.substr(ruta.size() - 4) == ".svg")  return "image/svg+xml";
    if (ruta.size() >= 4 && ruta.substr(ruta.size() - 4) == ".ico")  return "image/x-icon";
    return "text/plain; charset=utf-8";
}

string Servidor::construirRespuesta(int codigo, const string& mime, const string& cuerpo) const {
    string estado;
    switch (codigo) {
        case 200: estado = "200 OK"; break;
        case 201: estado = "201 Created"; break;
        case 204: estado = "204 No Content"; break;
        case 400: estado = "400 Bad Request"; break;
        case 401: estado = "401 Unauthorized"; break;
        case 404: estado = "404 Not Found"; break;
        case 405: estado = "405 Method Not Allowed"; break;
        case 409: estado = "409 Conflict"; break;
        case 415: estado = "415 Unsupported Media Type"; break;
        case 500: estado = "500 Internal Server Error"; break;
        default:  estado = "500 Internal Server Error";
    }

    return "HTTP/1.1 " + estado + "\r\n"
         + "Content-Type: " + mime + "\r\n"
         + "Content-Length: " + to_string(cuerpo.size()) + "\r\n"
         + "Access-Control-Allow-Origin: *\r\n"
         + "Access-Control-Allow-Methods: GET, POST, PUT, DELETE, OPTIONS\r\n"
         + "Access-Control-Allow-Headers: Content-Type\r\n"
         + "Connection: close\r\n"
         + "\r\n"
         + cuerpo;
}

string Servidor::construirRespuestaConCookie(int codigo, const string& mime, const string& cuerpo, const string& setCookie) const {
    string respuesta = construirRespuesta(codigo, mime, cuerpo);
    size_t pos = respuesta.find("\r\n");
    if (pos != string::npos && !setCookie.empty()) {
        respuesta.insert(pos + 2, "Set-Cookie: " + setCookie + "\r\n");
    }
    return respuesta;
}

string Servidor::generarSessionId() {
    static std::random_device rd;
    static std::mt19937_64 gen(rd());
    static std::uniform_int_distribution<uint64_t> dist;

    uint64_t a = dist(gen);
    uint64_t b = dist(gen);

    char buf[33];
    snprintf(buf, sizeof(buf), "%016llx%016llx", (unsigned long long)a, (unsigned long long)b);
    return string(buf);
}

string Servidor::crearSesion(const string& usuario, const string& rol) {
    string id = generarSessionId();
    time_t ahora = time(nullptr);

    sesiones[id] = Sesion{usuario, rol, ahora, ahora, ahora + DURACION_SESION};
    return id;
}

bool Servidor::validarSesion(const string& id, Sesion& salida) {
    auto it = sesiones.find(id);
    if (it == sesiones.end()) return false;

    time_t ahora = time(nullptr);
    if (ahora > it->second.expira) {
        sesiones.erase(it);
        return false;
    }

    it->second.ultimaActividad = ahora;
    salida = it->second;
    return true;
}

string Servidor::manejarAPI(const string& peticion, const string& ruta, const string& metodo, const string& cuerpo) {
    if (metodo == "OPTIONS") return construirRespuesta(204, "text/plain", "");

    if (ruta == "/api/login" && metodo == "POST") {
        string user = extraerValorJSON(cuerpo, "usuario");
        string pass = extraerValorJSON(cuerpo, "contrasena");

        if (user.empty() || pass.empty()) {
            return construirRespuesta(400, "application/json; charset=utf-8", "{\"ok\":false,\"error\":\"Datos incompletos\"}");
        }

        auto u = baseDatos.buscarUsuario(user);
        
        if (!u || u->getContrasena() != pass) {
            cout << "[LOGIN FALLIDO] " << user << "\n";
            return construirRespuesta(401, "application/json; charset=utf-8", "{\"ok\":false,\"error\":\"Credenciales inválidas\"}");
        }

        string sessionId = crearSesion(u->getUsuario(), u->getRol());
        string setCookie = "sessionId=" + sessionId + "; Path=/; HttpOnly; SameSite=Lax; Max-Age=" + to_string(DURACION_SESION);

        cout << "[LOGIN OK] " << user << " (" << u->getRol() << ")\n";

        string json = "{\"ok\":true,"
                      "\"usuario\":\"" + escaparJSON(u->getUsuario()) + "\","
                      "\"nombre\":\""  + escaparJSON(u->getNombre())  + "\","
                      "\"rol\":\""     + escaparJSON(u->getRol())     + "\"}";

        return construirRespuestaConCookie(200, "application/json; charset=utf-8", json, setCookie);
    }
    else if (ruta == "/api/logout" && metodo == "POST") {
        string sessionId = extraerCookie(peticion, "sessionId");
        if (!sessionId.empty()) {
            sesiones.erase(sessionId);
            cout << "[LOGOUT] sesión " << sessionId.substr(0, 8) << "...\n";
        }
        string setCookie = "sessionId=; Path=/; HttpOnly; SameSite=Lax; Max-Age=0";
        return construirRespuestaConCookie(200, "application/json; charset=utf-8", "{\"ok\":true}", setCookie);
    }

    string sessionId = extraerCookie(peticion, "sessionId");
    Sesion s;
    bool autenticado = !sessionId.empty() && validarSesion(sessionId, s);

    if (ruta == "/api/perfil" && metodo == "GET") {
        if (!autenticado) return construirRespuesta(401, "application/json; charset=utf-8", "{\"error\":\"No autenticado\"}");
        string json = "{\"usuario\":\"" + escaparJSON(s.usuario) + "\",\"rol\":\"" + escaparJSON(s.rol) + "\"}";
        return construirRespuesta(200, "application/json; charset=utf-8", json);
    }

    if (ruta == "/api/usuarios" && metodo == "GET") {
        if (!autenticado) return construirRespuesta(401, "application/json; charset=utf-8", "{\"error\":\"No autenticado\"}");
        auto lista = baseDatos.listarUsuarios();
        string json = "[";
        for (size_t i = 0; i < lista.size(); i++) {
            if (i > 0) json += ",";
            json += "{\"nombre\":\""    + escaparJSON(lista[i]->getNombre())    + "\",";
            json += "\"usuario\":\""    + escaparJSON(lista[i]->getUsuario())   + "\",";
            json += "\"rol\":\""        + escaparJSON(lista[i]->getRol())       + "\"}";
        }
        json += "]";
        return construirRespuesta(200, "application/json; charset=utf-8", json);
    }
    else if (ruta == "/api/usuarios" && metodo == "POST") {
        if (!autenticado) return construirRespuesta(401, "application/json; charset=utf-8", "{\"error\":\"No autenticado\"}");
        
        string nombre = extraerValorJSON(cuerpo, "nombre");
        string user = extraerValorJSON(cuerpo, "usuario");
        string pass = extraerValorJSON(cuerpo, "contrasena");
        string rol = extraerValorJSON(cuerpo, "rol");

        unique_ptr<Usuario> u;
        if (rol == "alumno") u = make_unique<Alumno>(nombre, user, pass);
        else if (rol == "maestro") u = make_unique<Maestro>(nombre, user, pass);
        else if (rol == "admin") u = make_unique<Administrador>(nombre, user, pass);
        else return construirRespuesta(400, "application/json; charset=utf-8", "{\"error\":\"Rol inválido\"}");

        if (!u->esValido()) return construirRespuesta(400, "application/json; charset=utf-8", "{\"error\":\"Datos inválidos\"}");
        if (baseDatos.existeUsuario(u->getUsuario())) return construirRespuesta(409, "application/json; charset=utf-8", "{\"error\":\"Usuario ya existe\"}");
        if (!baseDatos.guardarUsuario(*u)) return construirRespuesta(500, "application/json; charset=utf-8", "{\"error\":\"Error de BD\"}");
        
        return construirRespuesta(201, "application/json; charset=utf-8", "{\"ok\":true}");
    }
    else if (ruta.rfind("/api/usuarios/", 0) == 0 && metodo == "PUT") {
        if (!autenticado) return construirRespuesta(401, "application/json; charset=utf-8", "{\"error\":\"No autenticado\"}");
        
        string usuario = ruta.substr(14);
        if (!baseDatos.existeUsuario(usuario)) return construirRespuesta(404, "application/json; charset=utf-8", "{\"error\":\"Usuario no encontrado\"}");
        
        string nombre = extraerValorJSON(cuerpo, "nombre");
        string pass = extraerValorJSON(cuerpo, "contrasena");
        string rol = extraerValorJSON(cuerpo, "rol");

        unique_ptr<Usuario> u;
        if (rol == "alumno") u = make_unique<Alumno>(nombre, usuario, pass);
        else if (rol == "maestro") u = make_unique<Maestro>(nombre, usuario, pass);
        else if (rol == "admin") u = make_unique<Administrador>(nombre, usuario, pass);
        else return construirRespuesta(400, "application/json; charset=utf-8", "{\"error\":\"Rol inválido\"}");

        if (!u->esValido()) return construirRespuesta(400, "application/json; charset=utf-8", "{\"error\":\"Datos inválidos\"}");
        if (!baseDatos.actualizarUsuario(*u)) return construirRespuesta(500, "application/json; charset=utf-8", "{\"error\":\"Error de BD\"}");
        
        return construirRespuesta(200, "application/json; charset=utf-8", "{\"ok\":true}");
    }
    else if (ruta.rfind("/api/usuarios/", 0) == 0 && metodo == "DELETE") {
        if (!autenticado) return construirRespuesta(401, "application/json; charset=utf-8", "{\"error\":\"No autenticado\"}");
        
        string usuario = ruta.substr(14);
        if (!baseDatos.existeUsuario(usuario)) return construirRespuesta(404, "application/json; charset=utf-8", "{\"error\":\"Usuario no encontrado\"}");
        if (!baseDatos.eliminarUsuario(usuario)) return construirRespuesta(500, "application/json; charset=utf-8", "{\"error\":\"Error de BD\"}");
        
        return construirRespuesta(200, "application/json; charset=utf-8", "{\"ok\":true}");
    }

    return construirRespuesta(405, "application/json; charset=utf-8", "{\"error\":\"Método no permitido\"}");
}

string Servidor::servirArchivo(const string& ruta) const {
    if (ruta.find("..") != string::npos) {
        return construirRespuesta(400, "text/plain; charset=utf-8", "Ruta no permitida");
    }

    string archivo = ruta.substr(1);
    string contenido = leerArchivo(carpetaPublic + archivo);

    if (contenido.empty() && carpetaPublic.empty()) {
        contenido = leerArchivo("Public/" + archivo);
    }

    if (contenido.empty()) {
        return construirRespuesta(404, "text/html; charset=utf-8", "<h1>404 - No encontrado</h1>");
    }

    string mime = obtenerMIME(archivo);
    return construirRespuesta(200, mime, contenido);
}

string Servidor::leerArchivo(const string& ruta) const {
    ifstream archivo(ruta, ios::binary);
    if (!archivo.is_open()) return "";
    ostringstream ss;
    ss << archivo.rdbuf();
    return ss.str();
}

string Servidor::escaparJSON(const string& s) const {
    string r;
    for (char c : s) {
        switch (c) {
            case '"':  r += "\\\""; break;
            case '\\': r += "\\\\"; break;
            case '\n': r += "\\n";  break;
            case '\r': r += "\\r";  break;
            case '\t': r += "\\t";  break;
            default:   r += c;
        }
    }
    return r;
}

string Servidor::extraerValorJSON(const string& json, const string& clave) const {
    string patron = "\"" + clave + "\"";
    size_t pos = json.find(patron);
    if (pos == string::npos) return "";

    size_t dosPuntos = json.find(':', pos + patron.length());
    if (dosPuntos == string::npos) return "";

    size_t i = dosPuntos + 1;
    while (i < json.length() && (json[i] == ' ' || json[i] == '\t')) i++;

    if (i >= json.length()) return "";

    if (json[i] == '"') {
        i++;
        string valor;
        while (i < json.length() && json[i] != '"') {
            if (json[i] == '\\' && i + 1 < json.length()) {
                i++;
                switch (json[i]) {
                    case 'n': valor += '\n'; break;
                    case 't': valor += '\t'; break;
                    case 'r': valor += '\r'; break;
                    case '"': valor += '"';  break;
                    case '\\': valor += '\\'; break;
                    default: valor += json[i];
                }
            } else {
                valor += json[i];
            }
            i++;
        }
        return valor;
    } else {
        string valor;
        while (i < json.length() && json[i] != ',' && json[i] != '}' && json[i] != ' ') {
            valor += json[i];
            i++;
        }
        return valor;
    }
}

void Servidor::ejecutar() {
    if (!baseDatos.conectar()) {
        cerr << "No se pudo conectar a la BD\n";
        return;
    }

    if (crearSocket() == INVALID_SOCKET) {
        cerr << "No se pudo iniciar el servidor\n";
        return;
    }
    cout << "Servidor escuchando en http://localhost:" << puerto << "\n";

    while (true) {
        sockaddr_in clienteDir;
        socklen_t tam = sizeof(clienteDir);
        int cliente = accept(socketServidor, (sockaddr*)&clienteDir, &tam);
        if (cliente == INVALID_SOCKET) continue;

        string peticion = leerPeticionCompleta(cliente);
        if (peticion.empty()) {
            CLOSE_SOCKET(cliente);
            continue;
        }

        string metodo = extraerMetodo(peticion);
        string ruta   = normalizarRuta(extraerRuta(peticion));
        string cuerpo = extraerCuerpo(peticion);

        cout << "[REQ] " << metodo << " " << ruta << "\n";

        string respuesta;
        if (ruta.rfind("/api/", 0) == 0) {
            respuesta = manejarAPI(peticion, ruta, metodo, cuerpo);
        } else {
            respuesta = servirArchivo(ruta);
        }

        enviarRespuesta(cliente, respuesta);
        CLOSE_SOCKET(cliente);
    }
}

int main() {
    signal(SIGPIPE, SIG_IGN);
    Servidor servidor(8080, "", "data/sistema.db");
    servidor.ejecutar();
    return 0;
}