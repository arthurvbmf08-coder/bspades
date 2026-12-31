#pragma once

// Preencha com os dados do SEU projeto Firebase (veja FIREBASE.md).
// A "Web API Key" pode ficar no código: quem protege os dados são as regras do banco.
#define BSPADES_FIREBASE_API_KEY "AIzaSyCqlgUvf7Ek_Ocj5nzadB9y5IoSpPPYyIo"
// Exemplo: "https://meu-projeto-default-rtdb.firebaseio.com" (sem barra no final)
#ifndef BSPADES_FIREBASE_DB_URL
#define BSPADES_FIREBASE_DB_URL "https://bspades-48f62-default-rtdb.firebaseio.com"
#endif

// Endereços do login do Firebase (só mudam em testes).
#ifndef BSPADES_FIREBASE_AUTH_URL
#define BSPADES_FIREBASE_AUTH_URL "https://identitytoolkit.googleapis.com/v1/accounts:"
#define BSPADES_FIREBASE_TOKEN_URL "https://securetoken.googleapis.com/v1/token"
#endif
