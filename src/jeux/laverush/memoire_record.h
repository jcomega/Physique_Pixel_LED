#pragma once
// Record de LAVE RUSH gardé dans la NVS de la carte, espace « laverush » (clés score et duree) :
// fonctionne sans carte SD, reste après un redémarrage ou un nouveau programme. Écrit seulement
// quand le record est battu (rare : ménage la flash).
#include "record.h"

void chargerRecord(laverush::Record& r);           // absent ou absurde : pas de record
bool enregistrerRecord(const laverush::Record& r);
