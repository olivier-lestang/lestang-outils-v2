# Branches et procédure de rollback de la migration Godot

> Cadrage initialement préparé pour le lot 654, finalisé au lot 669
> ( lot 0 du canvas ). La migration avance par lots
> verticaux, chaque lot reste petit et révorable, et Flutter 3.50.4
> reste l oracle jusqu à la bascule ( lot 11 du canvas ). Rien de
> Flutter n est désinstallé avant la parité Release.

## Stratégie de branches

- Chaque lot Git ( 655, 660, … ) part de `main`, vit sur sa branche
  `lot-NNN-<sujet>`, et entre dans `main` par squash **sans
  `[skip ci]`**, après une CI de PR verte et le feu vert d Olivier.
- Un numéro sauté n est jamais réattribué rétroactivement : le
  cadrage préparé au lot 654 est finalisé au lot 669, sans faire
  redescendre les épingles.
- Le plafond des épingles ( `311-NNN` ), le build `pubspec` et les
  familles de tests marchent avec chaque lot : un lot = un commit
  squash = un point de rollback net.
- Les branches de lots **restent** après le squash ( comme les lots
  648 à 653 ) : elles sont l archive de revue et la preuve du
  dernier état validé de chaque lot.
- Les branches `ci-log-*` gardent les preuves d échec des jobs ; le
  dernier état connu d un job rouge s y trouve toujours.

## Rollback d un lot

1. Le lot fautif est un unique commit squash sur `main` :
   `git revert <sha-du-squash>` depuis un clone synchronisé, puis
   push **sans `[skip ci]`** pour rejouer la CI.
2. La CI doit repasser verte sur le run `main` avant toute relance du
   lot ; le SHA du run se vérifie avant tout rerun après correctif.
3. La branche du lot reste en place pendant la revert : le travail
   n est pas perdu, le lot repart de sa branche une fois corrigé.
4. Les épingles de plafond redescendent avec la revert : le
   `311-NNN`, le build `pubspec` et les familles reviennent à l état
   du commit précédent, aucun compteur ne dérive.

## Rollback de la migration entière

Tant que la bascule ( lot 11 ) n a pas eu lieu, `main` porte Godot ET
Flutter : l application Flutter 3.50.4 reste construisible et testée
à chaque lot, c est l oracle. Le rollback complet de la migration se
réduit donc à la revert des commits squash des lots Godot, dans
l ordre inverse. Après la bascule seulement, le rollback complet
exige l archive du dernier `main` pré-bascule : la revert du lot 11
réinstalle le chemin Flutter complet, runners GTK3 compris.

## Gardes à ne pas franchir pendant un rollback

- Ne jamais redémarrer un listener de runner avec un job en cours, ne
  pas changer le routage `changes`/`runners` sans décision explicite.
- Ne pas supprimer un SDK ( Flutter ou Godot ) avant la fin de la
  bascule : les deux toolchains cohabitent sur la bande des 11
  runners jusqu au lot 11.
- Un rollback ne modifie jamais le sandbox ni les cœurs `native/` :
  les lots Godot ne les réécrivent pas, la revert ne peut pas les
  casser.
