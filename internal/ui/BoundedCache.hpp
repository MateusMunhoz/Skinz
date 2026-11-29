#pragma once
#include <cstddef>
#include <cstdint>
#include <map>
#include <utility>

namespace ui {
// Cache limitado usado pelas miniaturas e cartoes do menu. Substitui o antigo
// "limpa tudo ao encher", que obrigava a redecodificar e redesenhar todos os
// cartoes visiveis de uma vez na thread do jogo.
//
// Cada pintura chama BeginPaint(): entradas usadas desde entao pertencem a
// pintura atual. Remove uma entrada por insercao quando cheio.
template<class Key, class Value>
class BoundedCache {
public:
    explicit BoundedCache(std::size_t capacity) : capacity_(capacity ? capacity : 1) {}

    void BeginPaint() noexcept { ++paint_; }

    // Ponteiro para o valor (que pode ser um unique_ptr nulo = "arquivo ausente")
    // ou nullptr se a chave nao esta no cache. Marca a entrada como usada.
    Value* Find(const Key& key) {
        const auto found = entries_.find(key);
        if (found == entries_.end()) return nullptr;
        found->second.lastUse = ++clock_;
        found->second.paint = paint_;
        return &found->second.value;
    }

    Value& Insert(const Key& key, Value value) {
        const auto existing = entries_.find(key);
        if (existing == entries_.end() && entries_.size() >= capacity_) {
            const auto victim = PickVictim();
            if (victim != entries_.end()) entries_.erase(victim);
        }
        auto& entry = entries_[key];
        entry.value = std::move(value);
        entry.lastUse = ++clock_;
        entry.paint = paint_;
        return entry.value;
    }

    void Clear() noexcept { entries_.clear(); }
    std::size_t Size() const noexcept { return entries_.size(); }
    std::size_t Capacity() const noexcept { return capacity_; }

private:
    struct Entry {
        Value value{};
        std::uint64_t lastUse = 0; // relogio crescente: maior = usado mais recentemente
        std::uint64_t paint = 0;   // pintura em que foi usado pela ultima vez
    };
    using Iterator = typename std::map<Key, Entry>::iterator;

    // Escolhe qual entrada sai quando o cache esta cheio. Chamado com o cache
    // cheio (entries_ nao vazio). Retornar entries_.end() deixa o cache
    // crescer uma entrada alem da capacidade nesta insercao.
    //
    // Disponivel: entries_ (std::map<Key, Entry>), clock_ e paint_ (atuais).
    // Restricao testada em BoundedCacheTests.cpp: uma entrada com
    // entry.paint == paint_ esta na tela agora; remove-la faz a proxima
    // pintura decodificar/desenhar de novo o que acabou de ser desenhado.
    Iterator PickVictim() {
        // LRU entre as entradas fora da pintura atual. Se todas estao na tela,
        // cresce uma entrada em vez de descartar algo que sera redesenhado ja.
        auto victim = entries_.end();
        for (auto it = entries_.begin(); it != entries_.end(); ++it) {
            if (it->second.paint == paint_) continue;
            if (victim == entries_.end() || it->second.lastUse < victim->second.lastUse) victim = it;
        }
        return victim;
    }

    std::map<Key, Entry> entries_;
    std::size_t capacity_;
    std::uint64_t clock_ = 0;
    std::uint64_t paint_ = 0;
};
} // namespace ui
