# 🔐 Sistema CRUD con Sesiones - C++ & Web

¡Bienvenido al sistema de administración de usuarios! Este proyecto implementa un **CRUD completo** con un frontend en **HTML, CSS y JavaScript**, y un backend en **C++** utilizando **Programación Orientada a Objetos (POO)**, **SQLite**, **Autenticación** y **Sesiones mediante Cookies**.

Este repositorio corresponde a la **Actividad 38: Sesiones mediante cookies**, donde el servidor recuerda al usuario autenticado en peticiones posteriores, protegiendo las rutas de la API y permitiendo cerrar sesión de forma segura.

---

## 🚀 Características Principales

* **Sesiones Persistentes:** Uso de un `unordered_map` en memoria para gestionar los IDs de sesión.
* **Cookies Seguras:** Envío del ID de sesión mediante `Set-Cookie` con atributos `HttpOnly` (previene XSS) y `SameSite=Lax` (previene CSRF).
* **Rutas Protegidas:** Endpoints como `/api/usuarios` y `/api/perfil` ahora requieren una sesión válida (`401 Unauthorized` si no la hay).
* **Cierre de Sesión (Logout):** Invalida la sesión en el servidor (borra del `map`) y elimina la cookie del navegador (`Max-Age=0`).
* **Generación Segura de IDs:** Uso de `std::random_device` + `mt19937_64` para crear IDs de 128 bits (imposibles de adivinar).

---

## 🏗️ Flujo de Autenticación y Sesión

### 1. Login (`POST /api/login`)
* El cliente envía sus credenciales.
* El servidor las valida contra SQLite.
* Si son correctas, genera un **ID de sesión** aleatorio.
* Guarda la sesión en un `unordered_map` en memoria: `id -> { usuario, rol, expira }`.
* Responde con `Set-Cookie: sessionId=...; HttpOnly; SameSite=Lax`.

### 2. Peticiones Protegidas
* El navegador envía automáticamente la cookie `sessionId` en cada petición.
* El servidor intercepta la cabecera `Cookie`, extrae el ID y busca en el `map`.
* Si la sesión es válida y no expiró, se procesa la petición.
* Si no hay sesión o expiró → `401 Unauthorized`.

### 3. Logout (`POST /api/logout`)
* El servidor elimina la sesión del `map`.
* Responde con `Set-Cookie` usando `Max-Age=0` para que el navegador borre la cookie.
* El usuario es redirigido a `login.html`.

---

## 📂 Estructura del Proyecto

```text
Mi-Proyecto/
│
├── servidor.cpp       # Código fuente C++ (Backend)
├── servidor           # Ejecutable compilado
├── data/
│   └── sistema.db     # Base de datos SQLite
│
├── index.html         # Panel de administración (CRUD)
├── login.html         # Página de inicio de sesión
├── styless.css        # Estilos y diseño
├── app.js             # Lógica del cliente (Fetch API)
│
├── mi.png             # Logo del sistema
└── fondo.gif          # Imagen de fondo
