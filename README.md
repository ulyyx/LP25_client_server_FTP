# LP25_client_server_FTP
Dépot git du projet de FTP client serveur LP25

## Compilation et test du client/serveur

Depuis la racine du projet, compiler les deux programmes avec `make`.
Si `make` n'est pas installé sous Ubuntu/WSL, installez les outils nécessaires
avec `sudo apt update && sudo apt install build-essential`.

Dans un premier terminal, démarrer le serveur en indiquant le mot de passe
requis et, facultativement, le port d'écoute :

```sh
./bin/server_app -p arg1
```

Le serveur écoute par défaut sur le port `2121`. Pour choisir un autre port,
utiliser `-P` ou `--port` :

```sh
./bin/server_app -p arg1 -P 9000
```

Les autres options disponibles sont `-r DIR` / `--root DIR` pour indiquer le
répertoire racine (par défaut `./ftp_root`) et `-m` / `--multi` pour demander
le mode multi-connexions. `-h` / `--help` affiche l'aide.

Dans un second terminal, vérifier la connexion en envoyant le message de test :

```sh
./bin/client_app -s 127.0.0.1 -p arg1 -T
```

L'option `-T` envoie exactement `test` au serveur, qui l'affiche dans son
terminal. Le client et le serveur utilisent le même port par défaut ; en cas
de port personnalisé, utiliser par exemple `-P 9000` aussi côté client.

Le serveur exige actuellement `-p`, mais la vérification du mot de passe
n'est pas encore implémentée. Pour supprimer les exécutables, utiliser
`make clean`.
