# LP25_client_server_FTP
Dépot git du projet de FTP client serveur LP25

## Compilation et test du client/serveur

Depuis la racine du projet, compiler les deux programmes avec `make`.
Si `make` n'est pas installé sous Ubuntu/WSL, installez les outils nécessaires
avec `sudo apt update && sudo apt install build-essential`.
Il faudra également installer la bibliothèque logicielle de compression zlib
avec `sudo apt install zlib1g-dev`.

Dans un premier terminal, démarrer le serveur en indiquant le mot de passe
requis et, facultativement, le port d'écoute :

```sh
mkdir -p ./ftp_root
./bin/server_app -p arg1
```

Le serveur écoute par défaut sur le port `2121`. Pour choisir un autre port,
utiliser `-P` ou `--port` :

```sh
./bin/server_app -p arg1 -P 9000
```

Les autres options disponibles sont `-r DIR` / `--root DIR` pour indiquer le
répertoire racine (par défaut `./ftp_root`) et `-m` / `--multi` pour demander
le mode multi-connexions. Dans ce mode, le serveur crée un processus enfant
avec `fork()` pour chaque client et continue d'accepter les nouvelles
connexions. `-h` / `--help` affiche l'aide.

Dans un second terminal, chaque connexion doit fournir un nom d'utilisateur
(`-U` / `--username`) et le mot de passe du serveur. Le nom, limité à 63
caractères alphanumériques, `_` ou `-`, détermine le sous-dossier personnel
créé dans la racine du serveur. Les commandes de transfert, de listage et de
suppression sont limitées à ce sous-dossier. Le nom choisit l'espace de
stockage et n'est pas un compte distinct : le mot de passe serveur reste
commun à tous les utilisateurs.

Vérifier la connexion en envoyant le message de test :

```sh
./bin/client_app -s 127.0.0.1 -U alice -p arg1 -T
```

L'option `-T` envoie exactement `test` au serveur, qui l'affiche dans son
terminal. Le client et le serveur utilisent le même port par défaut ; en cas
de port personnalisé, utiliser par exemple `-P 9000` aussi côté client.

Le serveur exige `-p` et vérifie le mot de passe à chaque connexion. Pour
supprimer les exécutables, utiliser `make clean`.

## Envoi et téléchargement de fichiers

Le client envoie un fichier local au serveur avec `-u` et `-f` :

```sh
./bin/client_app -s 127.0.0.1 -U alice -p arg1 -u -f ./documents/fichier.bin
```

Le nom de base du fichier est enregistré dans le sous-dossier personnel de
l'utilisateur (par exemple `./ftp_root/alice`), sous la racine du serveur, qui
doit exister (par défaut `./ftp_root`).
Si le chemin source est un dossier, son contenu est envoyé récursivement dans
un dossier distant portant le même nom :

```sh
./bin/client_app -s 127.0.0.1 -U alice -p arg1 -u -f ./documents
```

Pour le télécharger, `-f` indique le chemin local où enregistrer le fichier ;
son nom de base identifie le fichier dans le sous-dossier personnel :

```sh
./bin/client_app -s 127.0.0.1 -U alice -p arg1 -d -f ./telechargements/fichier.bin
```

Un dossier distant est également téléchargé récursivement vers le chemin donné
avec `-f`. Les opérations avec le nom d'utilisateur `alice` sont confinées à
`./ftp_root/alice`. L'option `-r` supprime un fichier ou un dossier distant,
y compris son contenu :

```sh
./bin/client_app -s 127.0.0.1 -U alice -p arg1 -d -f ./telechargements/documents
./bin/client_app -s 127.0.0.1 -U alice -p arg1 -r -f documents
```

## Interface ncurses et animations

Le client dispose d'une interface terminal en `ncurses` avec un menu
interactif (`-i`) et des animations de transfert en temps réel :

```sh
./bin/client_app -s 127.0.0.1 -U alice -p arg1 -f ./ftp_root -i
```

Le répertoire local de destination doit déjà exister. Les transferts utilisent
des blocs de 64 Kio ; le protocole transmet aussi la taille du fichier pour
que le destinataire sache quand le transfert est terminé.
