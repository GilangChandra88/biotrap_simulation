import { initializeApp } from "firebase/app";
import { getFirestore } from "firebase/firestore";

// Configuration from existing Arduino C++ code
const firebaseConfig = {
  apiKey: "AIzaSyDUkABg_nQCoqGat9nHVk49GFdaHg9gGgU",
  projectId: "biotrap-c07bd",
};

// Initialize Firebase
const app = initializeApp(firebaseConfig);
export const db = getFirestore(app);
