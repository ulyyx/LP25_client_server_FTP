# LP25_client_server_FTP
Dépot git du projet de FTP client serveur LP25

## Compilation et test du client/serveur

Depuis la racine du projet, compiler les deux programmes avec `make`.
Si `make` n'est pas installé sous Ubuntu/WSL, installez les outils nécessaires
avec `sudo apt update && sudo apt install build-essential`.

Dans un premier terminal, démarrer le serveur :

```sh
./server_app
```

Le serveur écoute par défaut sur le port `8080`. Un autre port peut être
indiqué en argument : `./server_app 9000`.

Dans un second terminal, envoyer un message :

```sh
./client_app 127.0.0.1 8080 "Hello world"
```

Le serveur affiche chaque message reçu. Pour supprimer les exécutables,
utiliser `make clean`.
