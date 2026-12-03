#ifndef Facultate_h
#define Facultate_h

#include "Student.h"
#include <vector>
#include <string>
#include <algorithm>

class Facultate {
private:
    std::string nume_facultate_;
    std::vector<Student> studenti_;

public:
    explicit Facultate(std::string nume) : nume_facultate_(nume) {
        if (nume.empty()){
            throw std::invalid_argument("Numele facultatii nu poate fi gol.");
        }
        // std::cout << "Constructor Facultate: " << nume_facultate_ << "\n";
    }

    // Facultate va folosi constructorii default de copiere

    void adauga_student(const Student& student) {
        // Verificam duplicatele
        auto it = std::find_if(studenti_.begin(), studenti_.end(), 
                                [&](const Student& s_existent) {
                                   return s_existent.get_id_student() == student.get_id_student();
                               });
        if (it != studenti_.end()) {
            std::cerr << "Warning: Studentul " << student.get_nume() 
                      << " (ID: " << student.get_id_student() 
                      << ") este deja in facultate.\n";
            return;
        }
        studenti_.push_back(student);
    }
    
    void adauga_student(Student&& student) { // Overload for rvalue reference
        auto it = std::find_if(studenti_.begin(), studenti_.end(),
                               [&](const Student& s_existent) {
                                   return s_existent.get_id_student() == student.get_id_student();
                               });
        if (it != studenti_.end()) {
            std::cerr << "Warning: Studentul " << student.get_nume() 
                      << " (ID: " << student.get_id_student() 
                      << ") este deja in facultate.\n";
            return;
        }
        studenti_.push_back(std::move(student)); 
    }

    int get_numar_studenti() const
    {
        return static_cast<int>(studenti_.size());
    }

    // Media facultatii: media aritmetica a mediilor studentilor cu cel putin un curs promovat.
    double calcul_medie_facultate() const {
        double suma = 0.0;
        int numar_studenti_cu_medie = 0;
        for (const auto& student : studenti_) {
            double medie = student.calcul_medie_generala();
            if (medie > 0.0) {
                suma += medie;
                ++numar_studenti_cu_medie;
            }
        }
        return (numar_studenti_cu_medie > 0) ? (suma / numar_studenti_cu_medie) : 0.0;
    }

    // Studentul cu cea mai mare medie; nullptr daca facultatea nu are studenti.
    const Student* cel_mai_bun_student() const {
        auto it = std::max_element(studenti_.begin(), studenti_.end(),
                                   [](const Student& a, const Student& b) {
                                       return a.calcul_medie_generala() < b.calcul_medie_generala();
                                   });
        return (it != studenti_.end()) ? &*it : nullptr;
    }


    friend std::ostream& operator<<(std::ostream& os, const Facultate& facultate) {
        os << "Facultate: " << facultate.nume_facultate_ << "\n";
        os << "----------------------------------------------------------\n";
        os << "Numar studenti: " << facultate.studenti_.size() << "\n";
        os << "Media facultatii: " << facultate.calcul_medie_facultate() << "\n";
        if (const Student* cel_mai_bun = facultate.cel_mai_bun_student()) {
            os << "Cel mai bun student: " << cel_mai_bun->get_nume()
               << " (media " << cel_mai_bun->calcul_medie_generala() << ")\n";
        }
        for (const auto& student : facultate.studenti_) {
            os << student << "---------------------\n";
        }
        return os;
    }
};

#endif