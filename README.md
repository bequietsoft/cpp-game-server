# Проект «Сервер REST API», C++ разработчик.
REST API-сервер многопользовательской игры на Boost.Asio/Beast:
- многопоточный сервер: strand на API-слой, пул воркеров, graceful shutdown;
- сессии по токенам, роутинг, статика с защитой от path traversal;
- PostgreSQL: пул соединений, лидерборд на стороне СУБД (ORDER BY, LIMIT/OFFSET);
- игровой код с юнит-тестами: детектор коллизий, генератор добычи;
- JSON-логирование (boost::log); 3D-клиент на three.js.
https://github.com/bequietsoft/cpp-gameserver