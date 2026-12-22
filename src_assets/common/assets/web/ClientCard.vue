<template>
    <div class="card p-2">
        <div class="card-body">
            <h2>{{ $t('client_card.clients') }}</h2>
            <br>
            <p>{{ $t('client_card.clients_desc') }}</p>
            <div class="card-group p-4 align-items-center">
                <a v-for="{ platform, icon, name, link } of clients" class="btn m-1" :class="[link && 'btn-success' || 'btn-secondary']" :href="link" target="_blank" @click="shouldOpen($event, link)"><i v-if="icon" :class="icon"></i> <span class="platform-text">{{ platform }}</span> [ {{ name }} ] </a>
            </div>
            <!-- apollo-lts: note on the fork owner's Windows client -->
            <p class="small">{{ $t('client_card.moonlight_desktop_lts_desc') }}</p>
            <i>* {{ $t('client_card.generic_moonlight_clients_desc') }}</i>
        </div>
    </div>
</template>

<style scoped>
    .platform-text {
        font-weight: bold;
    }
</style>

<script setup>
    const clients = [
        {
            platform: 'Android',
            icon: 'fa-brands fa-android',
            name: 'Artemis',
            link: 'https://github.com/ClassicOldSong/moonlight-android'
        },
        // apollo-lts: the fork owner's Windows client (only pre-releases so far, so not /releases/latest)
        {
            platform: 'Windows',
            icon: 'fa-brands fa-windows',
            name: 'Moonlight Desktop LTS',
            link: 'https://github.com/Adam4125-officiel/moonlight-desktop-lts/releases'
        },
        {
            platform: 'iOS',
            icon: 'fa-brands fa-apple',
            name: 'Coming soon...',
            link: ''
        },
        {
            platform: 'Desktop',
            icon: 'fa-solid fa-desktop',
            name: 'Coming soon...',
            link: ''
        }
    ]

    const shouldOpen = (e, link) => {
        if (!link) {
            e.preventDefault();
        }
    }
</script>
